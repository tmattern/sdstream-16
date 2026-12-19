/**************************************************\
*           S D S T R E A M _ I N O                * 
*           (c) 2026 - Daniel Coulom               *  
*           http://dcmoto.free.fr/                 *
*           http://forum.system-cfg.com/           *
*--------------------------------------------------*
* Ce code est distribue gratuitement dans l'espoir *
* qu'il sera utile, mais sans aucune  garantie  et *
* sans  engager  la  responsabilité  de  l'auteur. *
* Vous  pouvez  l' utiliser,  le  modifier  et  le *
* diffuser librement, en conservant cette  licence *
* et les références de l'auteur dans   toutes  les *
* copies. L'exploitation commerciale est interdite.*
\**************************************************/

/*
Communication parallele avec un ordinateur Thomson.
L'Arduino lit en sequentiel un fichier sur carte SD
et presente les octets un par un sur le port D.
La lecture est controlee par un signal envoye sur
la broche D8 par le module de decodage d'adresse
du module SDSTREAM.

A partir de la version 2026 le fichier selectionne
est uniquement le premier fichier trouve dans le
repertoire principal de la carte SD.
 
SD card management is adapted from SimpleSDAudio.
Visit SimpleSDAudio website for more information:
http://www.hackerspace-ffm.de/wiki/index.php?title=SimpleSDAudio
https://github.com/isramos/mico-shield/tree/master/libraries/SimpleSDAudio
*/

/***************************************************
*                Version 2026.12.03                *
****************************************************
Historique
2026.12.09 prototype mixte 8/16 bits V5 (amorcage 8 octets, Toxine)
2026.12.08 prototype FIFO mixte 8/16 bits, boucle AVR assembleur (Toxine)
2026.12.07 variante FIFO asynchrone (Toxine), base 2026.12.03
2026.12.03 selection du 1er fichier du repertoire
2021.04.28 ajout accolades a la macro SD_READ_BYTE
2020.04.28 procedure separee de lecture fichier
2020.04.27 choix du fichier dans le repertoire
2020.04.26 selection 1er fichier commencant par '_'
2020.02.27 broche D9 en entree (comme Arddrive)
2020.02.13 ajout de commentaires
2020.02.09 filtre anti-glitch sur broche D8
2020.02.08 erreurs signalees par clignotement LED
2020.02.07 pullup sur D8 (signal de lecture)
2020.02.06 suppression du buffer de 256 octets
2020.02.06 macro pour lire un octet de la carte SD
2020.01.30 amelioration de details
2020.01.29 correction d'une erreur stupide
2020.01.28 ajout d'un buffer de 256 octets
2020.01.25 integration fonctions SimpleSDAudio
2020.01.24 premiere version issue de sdanim7

Connexion ordinateur Thomson
Bus de donnees    --> Arduino D0-D7
Bus d'adresses    --> Module de decodage d'adresse
GND               --> GND SDSTREAM
VCC (+5V)         --> VCC SDSTREAM

Connexion module de decodage d'adresse de SDSTREAM
Bus d'adresses    --> Module de decodage d'adresse
Signal de lecture --> Arduino D8

Connexion module Catalex pour carte micro SD
 GND --> Arduino GND
 SCK --> Arduino D13
MISO --> Arduino D12
MOSI --> Arduino D11
 VCC --> Arduino VCC (5V)
  CS --> Arduino D10

Signification du clignotement de la diode D13
- 20 clignotements rapides : initialisation sans erreur
- N clignotements repetes a l'infini toutes les deux secondes
N=6: Erreur SPI/SD pendant le streaming
N=5: FIFO insuffisant pour la lecture demandee
N=4: Erreur d'initialisation de la carte SD
N=3: Erreur d'initialisation du systeme de fichiers
N=2: Fichier .sd non selectionne
N=1: Fichier .sd de longueur nulle

*/

/* ORGANISATION DU FIRMWARE 16 BITS
 * Le code Arduino conserve l'initialisation SD/FAT et le choix du fichier.
 * La presentation des octets au Thomson se fait exclusivement dans stream.S.
 * Ne pas placer de calcul supplementaire entre CMD18 et streamWordsAsm :
 * l'assembleur controle le rythme SPI et les acces D8 au cycle pres.
 * Voir docs/ARCHITECTURE.md et docs/LECTURE_DU_FIRMWARE.md. */
// SD card constants
#define SD_CARD_TYPE_SD1        1 /** Standard capacity V1 SD card */
#define SD_CARD_TYPE_SD2        2 /** Standard capacity V2 SD card */
#define SD_CARD_TYPE_SDHC       3 /** High Capacity SD card */
#define SD_PARTTYPE_UNKNOWN     0
#define SD_PARTTYPE_SUPERFLOPPY 1
#define SD_PARTTYPE_FAT16       2
#define SD_PARTTYPE_FAT32       3
#define SD_INIT_TIMEOUT      2000 /** temps maxi pour l'initialisation */
#define SD_READ_TIMEOUT       300 /** temps maxi pour le debut de la lecture d'un bloc */
#define SD_COMMAND_TIMEOUT    300 /** temps maxi pour repondre a une commande */
#define SD_READY_STATE       0x00 /** status for card in the ready state */
#define SD_IDLE_STATE        0x01 /** status for card in the idle state */
#define SD_ILLEGAL_COMMAND   0x04 /** status bit for illegal command */
#define SD_DATA_START_BLOCK  0xFE /** start data token for read or write single block*/

// SD card commands
#define SD_CMD0   0x00  /** GO_IDLE_STATE - init card in spi mode if CS low */
#define SD_CMD8   0x08  /** SEND_IF_COND - verify SD Memory Card interface operating condition.*/
#define SD_CMD9   0x09  /** SEND_CSD - read the Card Specific Data (CSD register), response R1 */
#define SD_CMD10  0x0A  /** SEND_CID - read the card identification information (CID register), response R1 */
#define SD_CMD12  0x0C  /** STOP_TRANSMISSION - end multiple block read sequence, response R1b */
#define SD_CMD13  0x0D  /** SEND_STATUS - read the card status register, response R2 */
#define SD_CMD16  0x10  /** SET_BLOCKLEN arg0[31:0]: block length, response R1 */
#define SD_CMD17  0x11  /** READ_SINGLE_BLOCK - read a single data block from the card, response R1 */
#define SD_CMD18  0x12  /** READ_MULTIPLE_BLOCK - read a multiple data blocks from the card, response R1 */
#define SD_CMD55  0x37  /** APP_CMD - escape for application specific command */
#define SD_CMD58  0x3A  /** READ_OCR - read the OCR register of a card */
#define SD_CMD59  0x3B  /** CRC_ON_OFF - Turns CRC option on or off, response R1 */
#define SD_ACMD41 0x29  /** SD_SEND_OP_COMD - Sends host capacity support information and activates the card's initialization process */

// SD card error codes
#define SD_ERROR_CMD0           0x01 /** timeout error for command CMD0 (initialize card in SPI mode), signal problem */
#define SD_ERROR_CMD8           0x02 /** CMD8 was not accepted - not a valid SD card */
#define SD_ERROR_ACMD41         0x03 /** ACMD41 initialization process timeout */
#define SD_ERROR_CMD58          0x04 /** card returned an error response for CMD58 (read OCR) */
#define SD_ERROR_CMD16          0x05 /** card returned an error response for CMD16 (set block len) */
#define SD_ERROR_VOLTMATCH      0x06 /** card operation voltage range doesn't match (2.7V - 3.6V) */
#define SD_ERROR_READ_TIMEOUT   0x07 /** timeout while waiting for start of read data */
#define SD_ERROR_READ           0x08 /** card returned error token when tried to read data */
#define SD_ERROR_CMD17          0x09 /** card returned an error response for CMD17 (read single block) */
#define SD_ERROR_CMD9           0x0e /** card returned an error response for CMD9  (read CSD) */
#define SD_ERROR_CMD10          0x0f /** card returned an error response for CMD10 (read CID) */
#define SD_ERROR_CMD18          0x10 /** card returned an error response for CMD18 (read multi block) */
#define SD_ERROR_INVAL_SECT0    0x30 /** No valid MBR/FAT-BS signature found in sector 0 */
#define SD_ERROR_INVAL_BS       0x31 /** Malformed FAT boot sector */
#define SD_ERROR_FAT12          0x32 /** FAT12 is not supported */
#define SD_ERROR_FAT_NOT_INIT   0x33 /** FAT not initialized properly */
#define SD_ERROR_DIR_EOC        0x34 /** End of cluster reached (not a real error, just information) */
#define SD_ERROR_FILE_NOT_FOUND 0x35 /** File not found after reaching end of directory */
#define SD_ERROR_EOF            0x38 /** End of file reached */

//MACRO to read one byte from SD card to SPDR register
#define SD_READ_BYTE {SPDR=0xff;while(!(SPSR &(1<<SPIF)));SPSR&=~(1<<SPIF);}

// SD card structures
typedef struct {
  uint8_t     Attributes;
  uint32_t    Size;               // in bytes
  uint32_t    FirstCluster;       // First cluster
  uint32_t    ActSector;          // 0 to (SD_FAT.SecPerClus - 1)
  uint32_t    ActBytePos;         // 0 to Size
} SD_File_t;

typedef struct  {
  uint8_t     PartType;           // Use this to test whether it is FAT16 or FAT32 or not initialized
  // Stuff from FAT boot sector
  uint8_t     SecPerClus;
  uint16_t    RsvdSecCnt;
  uint8_t     NumFATs;
  uint16_t    RootEntryCount;
  uint32_t    TotalSec;
  uint32_t    SecPerFAT;
  uint32_t    RootClus;
  // For cluster calculations
  uint8_t     ClusterSizeShift;
  uint32_t    ClusterCount;
  // Start addresses (all in blocks / sector addresses)
  uint32_t    BootSectorStart;    // Address of boot sector from FAT
  uint32_t    FatStart;           // First file allocation table starts here
  uint32_t    RootDirStart;       // Root directory starts here
  uint32_t    DataStart;          // Cluster 0 starts here
  uint32_t    ClusterEndMarker;   // if Cluster >= this then end of file reached.
} SD_FAT_t;

/* FileInfo contient le premier fichier normal trouve dans le
 * repertoire racine ; SD_FAT decrit sa geometrie et sa localisation. */
// SD card variables
SD_File_t FileInfo;      // information fichier
SD_FAT_t SD_FAT;         // FAT 
uint8_t  SD_type;        // type de la carte SD
uint8_t  SD_CSPin;       // numero de la broche CS de la carte SD
/* Tampon partage entre les fonctions FAT (512+1 octets) et le noyau.
 * L'alignement 256 est OBLIGATOIRE : stream.S ne modifie que l'octet
 * faible des pointeurs X/Z pour faire un FIFO circulaire de 256 octets.
 * Le noyau n'utilise pas les 513 octets comme 513 positions FIFO. */
uint8_t  SD_buffer[513] __attribute__((aligned(256))); // SD buffer must hold 512 bytes + 1

//Error code
uint8_t ErrorCode;

/////////////////////////////////////////////////////////////////////////////
// Reset function (inutilisee)
/////////////////////////////////////////////////////////////////////////////
void(* resetFunc) (void) = 0;       //declare reset function @ address 0

/////////////////////////////////////////////////////////////////////////////
// Programme principal
/////////////////////////////////////////////////////////////////////////////
/* SETUP
 * 1. Mettre PORTD en entree sans pull-up, D8 en entree avec pull-up.
 * 2. Initialiser la carte, le volume FAT et selectionner le premier fichier.
 * 3. Calculer l'adresse de depart pour CMD18 et regler le SPI a 8 MHz.
 * 4. Desactiver les interruptions avant la lecture a debit soutenu.
 * 5. Relire le fichier en boucle ; l'erreur quitte setup et loop() clignote.
 * Les clignotements au demarrage sont conserves du programme initial. */
void setup()
{
 uint32_t sdlba;                    //adresse physique dans la carte SD
 uint32_t sdfsize;                  //taille du fichier sdstream.sd
 uint8_t  r;                        //code retour des fonctions
 uint8_t  i;                        //indice de boucle

 /* Laisser le bus de donnees en haute impedance hors selection D8.
  * Le noyau assembleur active DDRD seulement pendant une lecture valide. */
 //Initialisation variables
 DDRD = 0;                          //configurer le port D en entree
 PORTD = 0;                         //supprimer les resistances pull-up du port D
 pinMode(8, INPUT_PULLUP);          //configurer en entree D8 (signal de lecture)
 pinMode(9, INPUT);                 //configurer en entree D9 (compatibilite Arddrive)
 SD_CSPin = 10;                     //numero de la broche CS de la carte SD

 //Clignotement rapide quand le PORTD est initialise
 pinMode(LED_BUILTIN, OUTPUT);      //D13 en sortie
 for(i = 0; i < 20; i++)            //boucle pour 20 clignotements
 {
  digitalWrite(LED_BUILTIN, HIGH);  //allumer la LED
  delay(50);                        //attendre 50 ms
  digitalWrite(LED_BUILTIN, LOW);   //eteindre la LED
  delay(50);                        //attendre 50 ms
 }
  
 //Initialisation carte SD
 r = SD_Init();                     //initialisation de la carte SD
 if(r){ErrorCode = 4; return;}      //en cas d'erreur retour code 4
 r = SD_Init_FileSystem();          //initialiser le systeme de fichiers
 if(r) {ErrorCode = 3; return;}     //en cas d'erreur retour code 3
 SD_SpiSetHighSpeed();              //frequence d'horloge maxi 

 /* Le streaming CMD18 lit des secteurs physiques successifs : le fichier
  * SD selectionne doit donc etre contigu sur la carte (pas de parcours FAT
  * pendant la diffusion). Cette condition est documentee dans MATERIEL.md. */
 //Selection du premier fichier du repertoire principal
 r = SD_SelectFirstFile(0UL, 0x18, &FileInfo);
 if(r) {ErrorCode = 2; return;}     //en cas d'erreur retour code 2
 sdfsize = FileInfo.Size;           //taille du fichier
 if(sdfsize == 0)                   //il n'y a rien à lire
 {ErrorCode = 1; return;}           //en cas d'erreur retour code 1

 /* L'argument des commandes SDHC est un numero de secteur (LBA).
  * Pour une ancienne carte SD standard, la commande attend une adresse octet. */
 //Calcul du LBA en fonction du type de carte (SD ou SDHC)
 sdlba = FileInfo.ActSector;        //le lba est le numero de bloc pour une carte SDHC    
 if (SD_type != SD_CARD_TYPE_SDHC)  //si la carte n'est pas SDHC
 sdlba <<= 9;                       //le lba est le numero d'octet

 //Tout est bon : clignotement rapide
 r = SPCR;                          //sauvegarde registre SPCR
 SPCR = 0;                          //arreter SPI
 pinMode(LED_BUILTIN, OUTPUT);      //D13 en sortie
 for(i = 0; i < 20; i++)            //boucle pour 20 clignotements
 {
  digitalWrite(LED_BUILTIN, HIGH);  //allumer la LED
  delay(50);                        //attendre 50 ms
  digitalWrite(LED_BUILTIN, LOW);   //eteindre la LED
  delay(50);                        //attendre 50 ms
 }
 SPCR = r;                          //redemarrer SPI 
 noInterrupts();                    //masquer les interruptions

 /* Cette boucle reexecute CMD18 / streaming / CMD12 sans resynchronisation
  * avec les lectures Thomson : le banc simavr couvre deux passes successives,
  * notamment sans octet FF de garde entre deux secteurs. */
 //Boucler sur la lecture du fichier selectionne
 while(1)
 {
  ErrorCode = ReadFile(sdlba, sdfsize);
  if(ErrorCode)
  {
   DDRD = 0;
   PORTD = 0;
   SPCR = 0;
   digitalWrite(SD_CSPin, HIGH);
   interrupts();                   //necessaire pour delay() dans loop()
   return;
  }
 }
}

////////////////////////////////////////////////////////////////////
// Prototype FIFO mixte 8/16 bits : A0 ignore, D8 seul.
// Experimental : valider D8 et timings electriques avec la sonde GPIO.
////////////////////////////////////////////////////////////////////
/* Interface C / assembleur AVR :
 *   buffer = adresse du FIFO aligne ; blocks = nombre de secteurs physiques.
 *   retour : 0 normal, 5 sous-remplissage FIFO, 6 anomalie SPI/protocole.
 * Appel avec SPI actif, premier transfert de CMD18 deja lance et
 * interruptions masquees. Tous les acces temporels D8 sont dans stream.S. */
extern "C" uint8_t streamWordsAsm(uint8_t *buffer, uint32_t blocks);

/* Lecture d'une passe du fichier :
 * - CMD18 commence la lecture multiblocs a l'adresse physique lba ;
 * - SPDR=FF amorce la lecture SPI que streamWordsAsm poursuit ;
 * - la routine assembleur fournit uniquement les 512 octets de chaque secteur
 *   (les marqueurs FE et CRC n'appartiennent pas au flux utile) ;
 * - CMD12 arrete la lecture une fois le flux termine.
 * On conserve la gestion historique des commandes ; pas de pilotage D8 en C. */
uint8_t ReadFile(uint32_t lba, uint32_t fsize)
{
 uint32_t blocks = (fsize >> 9) + ((fsize & 511) != 0);
 if (!blocks) return 1;
 if (SD_CardCommand(18, lba)) return 6;
 SPDR = 0xff;
 uint8_t error = streamWordsAsm(SD_buffer, blocks);
 if (error) return error;
 return SD_CardCommand(12, 0) ? 6 : 0;
}

/////////////////////////////////////////////////////////////////////////////
// Fonctions d'acces a la carte SD
/////////////////////////////////////////////////////////////////////////////

/**************************************************************************\
* Set CS High 
* Sends also one dummy byte to ensure MISO goes high impedance
\**************************************************************************/
void SD_SetCSHigh()
{
 digitalWrite(SD_CSPin, HIGH);
 SD_SpiSendByte(0xff);
}

/**************************************************************************\
* Sends a raw byte to the SPI - \param[in] b The byte to sent.
\**************************************************************************/
void SD_SpiSendByte(uint8_t b)
{
 SPDR = b;
 while(!(SPSR & (1 << SPIF))); /* wait for byte to be shifted out */
 SPSR &= ~(1 << SPIF);
}

/**************************************************************************\
* Send a command to the memory card which responses with a R1 response 
* (and possibly others).
* \param[in] command The command to send.
* \param[in] arg The argument for command.
* \returns The command answer.
\**************************************************************************/
/* Routine de commandes SD utilisee aussi apres une diffusion complete.
 * CMD12 consomme un octet de bourrage avant de lire sa reponse R1.
 * Elle n'active jamais le bus Thomson : PORTD/DDRD appartiennent au noyau. */
uint8_t SD_CardCommand(uint8_t cmd, uint32_t arg) 
{
 uint8_t response;
 uint8_t crc;
 uint16_t t0;
      
 // select card
 digitalWrite(SD_CSPin, LOW);

 // wait up to timeout if busy
 t0 = ((uint16_t)millis());
 while (SD_SpiReadByte() != 0xFF)
  if ((((uint16_t)millis()) - t0) >= SD_COMMAND_TIMEOUT) break;

 // send command
 SD_SpiSendByte(cmd | 0x40);

 // send argument
 SD_SpiSendByte((arg >> 24) & 0xff);
 SD_SpiSendByte((arg >> 16) & 0xff);
 SD_SpiSendByte((arg >>  8) & 0xff);
 SD_SpiSendByte((arg >>  0) & 0xff);
  
 // send CRC, only required for commands 0 and 8
 crc = 0xFF;
 if (cmd == SD_CMD0) crc = 0x95;  // correct crc for CMD0 with arg 0
 if (cmd == SD_CMD8) crc = 0x87;  // correct crc for CMD8 with arg 0X1AA
 SD_SpiSendByte(crc);

 // skip stuff byte for stop read
 if (cmd == SD_CMD12) SD_SpiReadByte();

 // wait for response
 for(uint8_t i = 0; i < 100; ++i)
 {
  response = SD_SpiReadByte();
  if(response != 0xff) break;
 }
 return response;
}

/**************************************************************************\
* Send an application specific command which responses with a R1 response 
* (and possibly others).
* \param[in] command The command to send.
* \param[in] arg The argument for command.
* \returns The command answer.
\**************************************************************************/
uint8_t SD_CardACommand(uint8_t cmd, uint32_t arg)
{
 SD_CardCommand(SD_CMD55, 0);
 return SD_CardCommand(cmd, arg);
}

/**************************************************************************\
 * Initialize the SD memory card.
 * Power up the card, set SPI mode.
 * Detects the card version (V1, V2, SDHC), sets sector length to 512.
 * return Zero if successfull, errorcode otherwise
\**************************************************************************/
/* Initialisation a frequence SPI reduite, detection SD1/SD2/SDHC,
 * puis commutation a 8 MHz par SD_SpiSetHighSpeed(). Aucun traitement
 * des octets video n'est effectue a ce stade. */
uint8_t SD_Init()
{
 uint8_t status;
 uint16_t t0;
 uint32_t arg;

 /* Setup ports */
 pinMode(SD_CSPin, OUTPUT);
 digitalWrite(SD_CSPin, HIGH);
 pinMode(MISO, INPUT);
 pinMode(SCK, OUTPUT);
 pinMode(MOSI, OUTPUT);
 pinMode(SS, OUTPUT);
  
 digitalWrite(SCK, LOW);
 digitalWrite(MOSI, LOW);
 digitalWrite(SS, HIGH);

 /*
 * SPI configuration: 
 * - enable uC for SPI master
 * - typical no interrupts are used for SPI
 * - data order: MSB is transmitted first
 * - clock polarity: CLK is low when idle
 * - clock phase: 1-0 > Sample, 0-1 > Setup
 * - clock frequency: less than 400kHz 
 *   (will be switched to higher value after initialization)
 */
 /* initialize SPI with lowest frequency; max. 400kHz during identification mode of card */
 SPCR = (0 << SPIE) | /* SPI Interrupt Enable */
        (1 << SPE)  | /* SPI Enable */
        (0 << DORD) | /* Data Order: MSB first */
        (1 << MSTR) | /* Master mode */
        (0 << CPOL) | /* Clock Polarity: SCK low when idle */
        (0 << CPHA) | /* Clock Phase: sample on rising SCK edge */
        (1 << SPR1) | /* Clock Frequency: f_OSC / 128 */
        (1 << SPR0);
 SPSR &= ~(1 << SPI2X); /* No doubled clock frequency */
  
 // must supply min of 74 clock cycles with CS high.
 SD_SetCSHigh();
 t0 = ((uint16_t)millis());
 for (uint8_t i = 0; i < 10; i++) SD_SpiSendByte(0xFF);

 // command to go idle in SPI mode
 while ((SD_CardCommand(SD_CMD0, 0)) != SD_IDLE_STATE)
  if ((((uint16_t)millis()) - t0) > SD_INIT_TIMEOUT) {SD_SetCSHigh(); return(SD_ERROR_CMD0);}
  
 // check SD version ( 2.7V - 3.6V + test pattern )
 SD_type = 0;
 if ((SD_CardCommand(SD_CMD8, 0x1AA) & SD_ILLEGAL_COMMAND)) SD_type = SD_CARD_TYPE_SD1;
    // Not done here: Test if SD or MMC card here using CMD55 + CMD1
 else
 {
  // only need last byte of r7 response
  SD_SpiReadByte();
  SD_SpiReadByte();
  status = SD_SpiReadByte();
  if ((status & 0x01) == 0) // card operation voltage range doesn't match
  {SD_SetCSHigh(); return(SD_ERROR_VOLTMATCH);}
  if (SD_SpiReadByte() != 0xAA) {SD_SetCSHigh(); return(SD_ERROR_CMD8);}
  SD_type = SD_CARD_TYPE_SD2;
 }
  
 // Turn CRC option off
 SD_CardCommand(SD_CMD59, 0);
  
 // initialize card and send host supports SDHC if SD2
 arg = (SD_type == SD_CARD_TYPE_SD2) ? 0X40000000 : 0;
 while ((SD_CardACommand(SD_ACMD41, arg)) != SD_READY_STATE) // check for timeout
  if ((((uint16_t)millis()) - t0) > SD_INIT_TIMEOUT) {SD_SetCSHigh(); return(SD_ERROR_ACMD41);}
  
 // if SD2 read OCR register to check for SDHC card
 if (SD_type == SD_CARD_TYPE_SD2)
 {
  if (SD_CardCommand(SD_CMD58, 0)) {SD_SetCSHigh(); return(SD_ERROR_CMD58);}
  // other implementation test only against 0x40 for SDHC detection...
  //if ((SD_SpiReadByte() & 0x40) == 0x40) SD_type = SD_CARD_TYPE_SDHC;
  if ((SD_SpiReadByte() & 0xC0) == 0xC0) SD_type = SD_CARD_TYPE_SDHC;
  // discard rest of ocr - contains allowed voltage range
  SD_SpiReadByte();
  SD_SpiReadByte();
  SD_SpiReadByte();
 }

 // set block size to 512 bytes
 if(SD_CardCommand(SD_CMD16, 512)) {SD_SetCSHigh(); return(SD_ERROR_CMD16);}
 SD_SetCSHigh();
 SD_SpiSetHighSpeed();
 return 0;
}

/**************************************************************************\
* Initialize the file system .
* Does the lower level initialization and * tries to find the boot sector 
* of the first FAT16 or FAT32 partition and parse it.
* Workbuf must hold at least 512 bytes.
* Workbuf will be used later also for following functions:
* - SD_SearchFile
* - SD_Dir
* \return Zero if successful, error code otherwise
\**************************************************************************/
/* Lire les secteurs de structure FAT une seule fois a l'initialisation.
 * Pendant la diffusion, la boucle assembleur accede directement aux blocs. */
uint8_t SD_Init_FileSystem()
{
 uint8_t  retval;
 uint8_t  PartType;
 uint16_t temp16;
 uint32_t temp32;
    
 SD_FAT.PartType = SD_PARTTYPE_UNKNOWN;
    
 // Try init SD-Card
 retval = SD_Init();
 if(retval) return(retval);
    
 // ==== MBR (partition table) access here =====
    
 // Read sector 0 
 retval = SD_ReadBlock(0);
 if(retval) return(retval);

 // Test for signature (valid not only for MBR, but FAT Boot Sector as well!)
 if((SD_buffer[0x1fe] != 0x55) || (SD_buffer[0x1ff] != 0xaa)) return(SD_ERROR_INVAL_SECT0);
    
 // Store most important MBR values for first partition
 PartType = SD_buffer[0x1be + 0x04];
 SD_FAT.BootSectorStart =  (uint32_t)SD_buffer[0x1be + 0x08] 
                        | ((uint32_t)SD_buffer[0x1be + 0x09] << 8UL)
                        | ((uint32_t)SD_buffer[0x1be + 0x0a] << 16UL)
                        | ((uint32_t)SD_buffer[0x1be + 0x0b] << 24UL);
    
    // Check MBR values for plausibility
    if(  ((SD_buffer[0x1be] & 0x7f) == 0)
      && ((PartType == 0x04) || (PartType == 0x06) || (PartType == 0x0B) 
           || (PartType == 0x0C) || (PartType == 0x0E)) )  
    {
        // MBR seems to contain valid FAT16/FAT32 partition entry
        SD_FAT.PartType = ((PartType == 0x0B) || (PartType == 0x0C)) ? SD_PARTTYPE_FAT32 : SD_PARTTYPE_FAT16;
    }
    else
    {
        // MBR seems to contain not an valid entry, so try for super-floppy now
        SD_FAT.BootSectorStart = 0UL;
        SD_FAT.PartType = SD_PARTTYPE_SUPERFLOPPY;
    }
    
    // ====== FAT access here ======
    
    // Read Boot-Sector and test for signature
    retval = SD_ReadBlock(SD_FAT.BootSectorStart);
    if(retval) return(retval);  

    // Test for signature (valid not only for MBR, but FAT Boot Sector as well!)
    if((SD_buffer[0x1fe] != 0x55) || (SD_buffer[0x1ff] != 0xaa)) return(SD_ERROR_INVAL_BS);
    
    // Plausibility checks for FAT
    if((SD_buffer[0x0b] != 0x00) || (SD_buffer[0x0c] != 0x02) || (SD_buffer[0x15] != 0xf8)) return(SD_ERROR_INVAL_BS);

    // Read fields that are same for FAT16 and FAT32
    SD_FAT.SecPerClus = SD_buffer[0x0d];
    SD_FAT.RsvdSecCnt = (uint16_t)SD_buffer[0x0e] | ((uint16_t)SD_buffer[0x0f]<<8U);
    if((SD_FAT.SecPerClus == 0) || (SD_FAT.RsvdSecCnt == 0)) return(SD_ERROR_INVAL_BS);
    SD_FAT.NumFATs = SD_buffer[0x10];
    SD_FAT.RootEntryCount = (uint16_t)SD_buffer[0x11] | ((uint16_t)SD_buffer[0x12]<<8U);
    
    temp16 = (uint16_t)SD_buffer[0x13] | ((uint16_t)SD_buffer[0x14]<<8U);
    temp32 = (uint32_t)SD_buffer[0x20] | ((uint32_t)SD_buffer[0x21]<<8U);
    temp32 |= ((uint32_t)SD_buffer[0x22]<<16U) | ((uint32_t)SD_buffer[0x23]<<24U);
    SD_FAT.TotalSec  = temp16 ? temp16 : temp32;
    
    temp16 = (uint16_t)SD_buffer[0x16] | ((uint16_t)SD_buffer[0x17]<<8U);
    temp32 = (uint32_t)SD_buffer[0x24] | ((uint32_t)SD_buffer[0x25]<<8U);
    temp32 |= ((uint32_t)SD_buffer[0x26]<<16U) | ((uint32_t)SD_buffer[0x27]<<24U);
    SD_FAT.SecPerFAT  = temp16 ? temp16 : temp32;
    
    // Calculate start sectors
    SD_FAT.FatStart = SD_FAT.BootSectorStart + (uint32_t)SD_FAT.RsvdSecCnt;
    SD_FAT.RootDirStart = SD_FAT.FatStart + SD_FAT.NumFATs * (uint32_t)SD_FAT.SecPerFAT;
    
    // Data area starts at cluster #2
    SD_FAT.DataStart = SD_FAT.RootDirStart;
    SD_FAT.DataStart += ((32 * (uint32_t)SD_FAT.RootEntryCount + 511)/512) - (2 * SD_FAT.SecPerClus);
    
    // determine shift that is same as multiply by SD_FAT.SecPerClus
    SD_FAT.ClusterSizeShift = 0;
    while (SD_FAT.SecPerClus != (1 << SD_FAT.ClusterSizeShift)) {
      // error if not power of 2
      if (SD_FAT.ClusterSizeShift++ > 7) return(SD_ERROR_INVAL_BS);
    }  
    
     // Calculate number and shifting of clusters
    // total data blocks
    SD_FAT.ClusterCount = SD_FAT.TotalSec - (SD_FAT.DataStart - SD_FAT.BootSectorStart);
    // divide by cluster size to get cluster count
    SD_FAT.ClusterCount >>= SD_FAT.ClusterSizeShift;  
    
    // determine if FAT16 or FAT32 (only by cluster count as done by M$)
    if (SD_FAT.ClusterCount < 4085) {
        // this would be FAT12, which is not supported
        SD_FAT.PartType = SD_PARTTYPE_UNKNOWN;
        return(SD_ERROR_FAT12);
    } else if (SD_FAT.ClusterCount < 65525) {
        SD_FAT.PartType = SD_PARTTYPE_FAT16;
        SD_FAT.ClusterEndMarker = 0xfff8UL;
    } else {
        temp32 = (uint32_t)SD_buffer[0x2c] | ((uint32_t)SD_buffer[0x2d]<<8U);
        temp32 |= ((uint32_t)SD_buffer[0x2e]<<16U) | ((uint32_t)SD_buffer[0x2f]<<24U);
        SD_FAT.RootDirStart = SD_Cluster2Sector(temp32);
        SD_FAT.PartType = SD_PARTTYPE_FAT32;
        SD_FAT.ClusterEndMarker = 0xffffff8UL;
    }
      
    return 0;
}

/**************************************************************************\
* Set SPI for full operation speed (up to 25 MHz).
* Will be called after first part of card 
* initialization was successful.
\**************************************************************************/
/* ATmega328P a 16 MHz : SPR1=SPR0=0 et SPI2X=1 donnent SCK=8 MHz.
 * A cette cadence, un octet SPI represente 16 cycles AVR. */
void SD_SpiSetHighSpeed(void)
{
 SPCR &= ~((1 << SPR1) | (1 << SPR0)); /* Clock Frequency: f_OSC / 4 */
 SPSR |= (1 << SPI2X);         /* Doubled Clock Frequency: f_OSC / 2 */
}

/**************************************************************************\
* Receives a raw byte from the SPI.
* \returns The byte which should be read.
\**************************************************************************/
uint8_t SD_SpiReadByte()
{
 SPDR = 0xff; /* send dummy data for receiving some */
 while(!(SPSR & (1 << SPIF)));
 SPSR &= ~(1 << SPIF);
 return SPDR;
}

/**************************************************************************\
* Read a 512 byte block from an SD card.
* \param[in] blockNumber Logical block to be read.
* \param[out] dst Pointer to the location that will receive the data.
* \return 0 is returned for success, error code otherwise
\**************************************************************************/
/* Lecture ponctuelle de 512 octets pour les metadonnees FAT.
 * Ne pas confondre avec la lecture CMD18 a haut debit de stream.S. */
uint8_t SD_ReadBlock(uint32_t blockNumber) 
{
  uint8_t status;
  uint16_t t0;

 // use address if not SDHC card
 if (SD_type != SD_CARD_TYPE_SDHC) blockNumber <<= 9;
 if (SD_CardCommand(SD_CMD17, blockNumber)) {SD_SetCSHigh(); return(SD_ERROR_CMD17);}

 // wait for start block token
 t0 = ((uint16_t)millis());
 while ((status = SD_SpiReadByte()) == 0xFF)
  if ((((uint16_t)millis()) - t0) > SD_READ_TIMEOUT) {SD_SetCSHigh(); return(SD_ERROR_READ_TIMEOUT);}
 if (status != SD_DATA_START_BLOCK) {SD_SetCSHigh(); return(SD_ERROR_READ);}
  
 // transfer data
 SPDR = 0xFF;
 for (uint16_t i = 0; i < 512; i++)
 {
  while (!(SPSR & (1 << SPIF)));
  SD_buffer[i] = SPDR;
  SPDR = 0xFF;
 }
 while (!(SPSR & (1 << SPIF)));
 SD_buffer[512] = SPDR;

 // discard CRC
 SD_SpiReadByte();
 SD_SpiReadByte();
 SD_SetCSHigh();

 return 0;
}

/**************************************************************************\
* Returns the first sector of a given cluster
\**************************************************************************/
uint32_t SD_Cluster2Sector(uint32_t cluster)
{
 return((cluster << SD_FAT.ClusterSizeShift) + SD_FAT.DataStart);
}

/**************************************************************************\
* Select the first file in the root directory.
* If file is found, fileinfo gets filled with file attributes, 
* file size in bytes and first cluster.
* return Zero if successfull, error code otherwise
\**************************************************************************/
/* Selection du premier fichier ordinaire trouve dans le repertoire.
 * Le transfert ulterieur est sequentiel en LBA ; un fichier fragmente
 * necessiterait un autre mecanisme, absent de ce firmware. */
uint8_t SD_SelectFirstFile(const uint8_t maskSet, const uint8_t maskUnset, SD_File_t *fileinfo)
{
 uint16_t maxsect = SD_FAT.SecPerClus;
 uint32_t startsect;
 uint8_t  attrib;
 uint8_t  select;
 uint16_t j; 
 char     fnentry[12];

 if((SD_FAT.PartType != SD_PARTTYPE_FAT16) && (SD_FAT.PartType != SD_PARTTYPE_FAT32))
   return(SD_ERROR_FAT_NOT_INIT);
 
 startsect = SD_FAT.RootDirStart; //Secteur de debut du repertoire principal
 maxsect = SD_FAT.SecPerClus;     //Nombre de secteurs scrutes (un seul cluster en FAT32) 
 if(SD_FAT.PartType == SD_PARTTYPE_FAT16)
   maxsect = (uint16_t)((32 * (uint32_t)SD_FAT.RootEntryCount + 511)/512);

 select = 0; //pas de fichier selectionne
  uint8_t retval = SD_ReadBlock(startsect);
 if(retval) return(retval);
        
 for(j = 0; j < 512; j += 32) //boucle sur les entrees de repertoire
 {
  // Last entry when first character of filename == 0
  if(SD_buffer[j] == 0) break;        //fin de repertoire, aucun fichier trouve    
  if(SD_buffer[j] == 0xe5) continue;  //skip deleted files
  attrib = SD_buffer[j+0x0b];         //attibut de l'entree de repertoire
  if(attrib != 0x20) continue;        //ce n'est pas un fichier valide
  select = 1;                         //le premier fichier trouve est selectionne
  break;
 }
 
 //si le fichier a ete selectionne 
 if(select) 
 {
  fileinfo->Attributes = attrib;
  fileinfo->Size = (uint32_t)SD_buffer[j+0x1c] | (((uint32_t)SD_buffer[j+0x1d])<<8) 
   | (((uint32_t)SD_buffer[j+0x1e])<<16) | (((uint32_t)SD_buffer[j+0x1f])<<24);
  if(SD_FAT.PartType == SD_PARTTYPE_FAT16)
    {fileinfo->FirstCluster = (uint32_t)SD_buffer[j+0x1a] | (((uint32_t)SD_buffer[j+0x1b])<<8);}
  else
    {fileinfo->FirstCluster = (uint32_t)SD_buffer[j+0x1a] | (((uint32_t)SD_buffer[j+0x1b])<<8) 
     | (((uint32_t)SD_buffer[j+0x14])<<16) | (((uint32_t)SD_buffer[j+0x15])<<24);} 
                    
  // Initialize some things
  fileinfo->ActSector = SD_Cluster2Sector(fileinfo->FirstCluster);
  fileinfo->ActBytePos = 0;
  return 0; 
 }

 //si le fichier n'a pas ete selectionne 
 if(SD_FAT.PartType == SD_PARTTYPE_FAT16) return(SD_ERROR_FILE_NOT_FOUND);
 return(SD_ERROR_DIR_EOC);
}

/* Boucle Arduino normale, atteinte apres sortie de setup().
 * ErrorCode commande le nombre de clignotements. Le succes nominal reste
 * dans la boucle ReadFile() de setup(), interruptions masquees. */
void loop(void)
{
 //Clignotement de la diode D13 toutes les deux secondes
 //Le nombre de clignotements est le code erreur
 //4: Erreur d'initialisation de la carte SD
 //3: Erreur d'initialisation du systeme de fichiers
 //2: Fichier .sd non selectionne
 //1: Fichier .sd de longueur nulle

 uint8_t i;                         //indice de boucle
 SPCR = 0;                          //arreter SPI
 pinMode(LED_BUILTIN, OUTPUT);      //D13 en sortie
 for(i = 0; i < ErrorCode; i++)     //ErrorCode est le nombre de clignotements
 {
  digitalWrite(LED_BUILTIN, HIGH);  //allumer la LED 
  delay(500);                       //attendre 500ms
  digitalWrite(LED_BUILTIN, LOW);   //eteindre la LED
  delay(500);                       //attendre 500ms
 }
 delay(2000);                       //attendre 2s avant de recommencer 
}

                      
