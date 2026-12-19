# Guide de lecture du firmware SDSTREAM 8/16 bits

Les fichiers principaux sont `firmware/word_fifo/word_fifo.ino` et
`firmware/word_fifo/stream.S`. Le premier gère l'initialisation SD/FAT et la
boucle de fichier, le second pilote **au cycle AVR** la lecture continue,
le tampon et le bus de données. Leur exécutable n'a pas été modifié lors
de cette passe de documentation.

## 1. Parcours du sketch Arduino

- **`setup()`** libère PORTD, active le pull-up de D8, configure SPI,
  initialise la carte SD et FAT, puis sélectionne le premier fichier normal
  du répertoire racine. Il calcule la position physique du fichier et masque
  les interruptions avant de commencer la diffusion.
- **`ReadFile(lba, fsize)`** calcule le nombre de secteurs de 512 octets,
  envoie `CMD18`, écrit `0xFF` dans `SPDR` pour amorcer le pipeline,
  appelle `streamWordsAsm(SD_buffer, blocks)` et envoie `CMD12` au retour
  normal. Une erreur de noyau est propagée au code de clignotement.
- **Fonctions SD/FAT** : `SD_Init()`, `SD_Init_FileSystem()`,
  `SD_SelectFirstFile()` et `SD_ReadBlock()` s'exécutent pendant la préparation
  du fichier et ne pilotent pas les accès vidéo temps réel.
- **`loop()`** n'est pas la boucle de streaming ; elle indique les erreurs
  par clignotement après une sortie de `setup()`.

Le tableau `SD_buffer[513]` conserve l'usage des fonctions FAT. Son
**alignement à 256 octets** permet à la routine assembleur de l'utiliser
comme FIFO circulaire sur ses 256 premières positions, en incrémentant
uniquement l'octet faible de `X` et `Z`.

## 2. Contrat de la routine assembleur

```c
extern "C" uint8_t streamWordsAsm(uint8_t *buffer, uint32_t blocks);
```

- **Entrée** : adresse alignée du FIFO, nombre de secteurs ; première
  transaction SPI de `CMD18` en cours ; interruptions masquées.
- **Sortie** : `0` pour succès, `5` si une lecture consommerait des octets
  absents du FIFO, `6` pour un problème SPI / marqueur du protocole SD.
- **Registres** : `X` (`r26:r27`) lit le FIFO ; `Z` (`r30:r31`) l'écrit ;
  `r18` et `r19` portent les prochains octets à présenter ; `r20` garde
  l'octet SPI, `r21` identifie DATA/CRC/TOKEN, `r25` porte la disponibilité,
  `r12`–`r15` comptent les secteurs restants.
- **ABI AVR-GCC** : `r12`–`r16` sont sauvegardés puis restaurés ; `r1`
  reste nul ; le résultat est dans `r24`.

## 3. Les trois macros du noyau

| Macro | Objet | Particularité |
| --- | --- | --- |
| `MOTO_SELECT` | Attendre puis confirmer D8 bas, préparer PORTD et activer DDRD | Les deux sondages GPIO doivent garder leur ordre et leurs timings |
| `TAKE` | Attendre `SPIF`, lire `SPDR`, lancer immédiatement le SPI suivant | Le recouvrement SPI/calcul évite des cycles de retard |
| `PUSH_DATA` | Écrire `r20` dans le FIFO et incrémenter `r30` | `INC r30` modifie `SREG`, dont le bit Z sert à détecter une frontière de 256 o |
| `MOTO_ONE_BYTE` | Lire avec un seul octet disponible | N'émet jamais `r19` si une lecture de 16 bits demanderait un octet absent |

## 4. Parcours des états principaux

```text
CMD18 / SPI actif
    |
    v
TOKEN initial : chercher FE, ignorer FF
    |
    v
Préremplir 8 octets (FIFO)
    |
    v
DATA (512 octets par secteur)
  |    +-- LDA/LDB : un octet, D8 bas 16 cycles AVR
  |    +-- LDD/LDX/LDU/LDY/LDS : deux octets, D8 bas 32 cycles AVR
  |    +-- assembler le FIFO pendant les transferts SPI
    |
    v
CRC (2 octets ignorés)
    |
    +-- il reste des secteurs --> TOKEN (FF* puis FE) --> DATA
    |
    +-- tous secteurs lus --> vider FIFO --> fin --> CMD12
```

`r21` vaut `5` et `4` pendant les deux moitiés de la partie DATA, `3` puis
`2` pendant les deux octets CRC et `1` pendant la recherche du jeton du
secteur suivant. `MOTO_CHECKS=3` et `MOTO_DRAIN_CHECKS=6` déterminent
le nombre de sondages dans les chemins critiques.

## 5. Chemins d'exécution

- **Rapide** (`.Lfast_poll`) : utilisée pour des données avec une réserve
  suffisante et hors limite de page ; la boucle masque une partie du temps SPI
  par le service des lectures.
- **Lent** (`.Lslow_poll`) : prend en charge les limites de page et les
  transitions DATA/CRC ; l'occupation du FIFO y est recalculée.
- **Un octet** (`MOTO_ONE_BYTE`) : évite de placer un octet invalide sur
  PORTD lors d'une demande de mot avec FIFO presque vide.
- **TOKEN** (`.Ltok_poll`) : surveille les FF d'attente et le jeton FE,
  sans les écrire dans le FIFO des octets utiles.
- **Vidage** (`.Ldrain_poll`) : présente les données restantes du dernier
  secteur sans solliciter une lecture SPI supplémentaire.

Le matériel Thomson n'est pas exécuté par le banc simavr : ce dernier
**modélise** les durées des accès correspondant aux sept instructions.
Le modèle dit « cas A » conserve D8 bas pendant les deux accès successifs
constituant une lecture de mot 16 bits.

## 6. Branchements et préservation de l'assemblage

Les branches `BREQ`, `BRNE`, `BRLO`, etc. reposent sur `SREG`.
Dans le code, la comparaison doit précéder directement le branchement
ou les indicateurs doivent être transmis explicitement. Dans le chemin
DATA lent, `PUSH_DATA` est une macro finissant par `INC r30` ; le `BRNE`
qui suit utilise **le Z de cet INC**, et non celui d'un ancien `CPI`.
La décrémentation du compteur de secteurs en 32 bits conserve la chaîne
`SUB` + `SBC` + `SBC` + `SBC`, puis `BREQ` sans intercaler d'opération
modifiant les drapeaux.

Les commentaires sont ajoutés **en dehors** des instructions et des
macros, précisément pour garantir le même ordonnancement AVR. Le code
machine issu des 854 octets de `.text` a été comparé bit à bit au
binaire de référence.

## 7. Test et diagnostic

```sh
make test                 # tests C et Python autonomes
make firmware             # AVR-GCC et Arduino CLI
bash scripts/test.sh      # trois secteurs, test de fumée simavr
bash scripts/stress.sh    # 256 scénarios : 21 secteurs × 2 passes
```

La campagne complète (`byte`, `word`, `mixed`, `triplets` ; FF = 0/8/32/128 ;
16 phases) avait donné `256/256 PASS` avec le code exécutable de référence.
Elle n'a pas été relancée ici, faute de simavr et AVR-GCC dans cet
environnement. Les commentaires n'excluent pas les essais matériels.
