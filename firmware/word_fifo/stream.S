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

/* ATmega328P, 16 MHz, SPI 8 MHz. GCC AVR ABI.
 * uint8_t streamWordsAsm(uint8_t *buffer, uint32_t blocks)
 * Enter with first CMD18 SPI transfer launched; interrupts disabled.
 * X = read pointer, Z = write pointer (increment only low byte).
 * r18:r19 next two bytes (r19 only valid when r25 >= 2), r20 raw byte, r21 phase (5/4 DATA,3/2 CRC,1 TOKEN),
 * r22 DATA quota or TOKEN read width, r23 scratch, r24=255,
 * r25 available (stable between selections); r12..15 sectors, r16=1.
 * La routine n'utilise que des registres AVR : le processeur Thomson n'est
 * pas emule ici. DDRD n'est mis en sortie que pour servir une selection D8.
 * r1 est nul selon l'ABI AVR-GCC ; la fonction ne modifie pas r1.
 */
/* Registres d'E/S au format adresse IN/OUT (pas adresse SRAM).
 * PB0 = D8 : bas lorsque le decodeur selectionne SDSTREAM.
 * PORTD = octet sur D0..D7 ; DDRD=FF conduit le bus, DDRD=00 le libere.
 * SPI est lu/relance par SPSR/SPDR (SPI2X configure dans le .ino). */
#define PINB_IO 3
#define DDRD_IO 10
#define PORTD_IO 11
#define SPSR_IO 45
#define SPDR_IO 46
/* Nombre fixe de sondages apres le premier octet presente.
 * Ces valeurs appartiennent au chemin temporel critique : toute modification
 * demande une nouvelle verification simavr et des mesures sur carte reelle. */
#define MOTO_CHECKS 3
#define MOTO_DRAIN_CHECKS 6
.text
.global streamWordsAsm
.type streamWordsAsm,@function
/* First D8 sample authorizes only the PORT latch (weak pull-ups).
 * Second sample directly gates DDRD. Check DDRD before consuming SPI.
 * One cycle faster to strong drive; no persistent pull-ups on rejection. */
/* Selection commune aux boucles de service.
 * 1. Attendre D8 bas, 2. charger PORTD avec le premier octet,
 * 3. revérifier D8, 4. activer DDRD uniquement si D8 est encore bas.
 * Si la selection est refusee, effacer PORTD avant de recommencer.
 * SBIC/SBIS sautent une instruction et NE consultent PAS SREG. */
.macro MOTO_SELECT poll,reject
    sbic PINB_IO,0
    rjmp \poll
    out PORTD_IO,r18
    sbis PINB_IO,0
    out DDRD_IO,r24
    sbis DDRD_IO,0
    rjmp \reject
.endm
/* Consommer un octet SPI termine (SPIF), puis amorcer immediatement
 * la prochaine lecture en transmettant FF. Le pipeline SPI avance en parallele
 * de la preparation du FIFO et des sondages D8. */
.macro TAKE
1: in r23,SPSR_IO
    sbrs r23,7
    rjmp 1b
    in r20,SPDR_IO
    out SPDR_IO,r24
.endm
/* Empiler l'octet SPI r20 dans le FIFO circulaire.
 * r30 est l'octet faible de Z : le FIFO commence a une adresse multiple de 256.
 * INC r30 positionne Z dans SREG quand il revient a zero (fin d'une page). */
.macro PUSH_DATA
    st Z,r20
    inc r30
.endm
/* Exactly one useful byte remains. Keep the same GPIO timing as the
 * ordinary path (including early SPI capture, except in the drain).
 * If D8 remains selected for a word, release the bus instead of ever
 * driving r19. Abort: the 6809 cannot be stalled or told to retry.
 */
/* Chemin securise lorsque r25 == 1, reutilise pour DATA/TOKEN/vidage.
 * Un octet est servi normalement ; si D8 reste bas pour un chargement de mot,
 * aucun second octet obsolete n'est presente : bus libere, code erreur 5.
 * with_spi=0 sert uniquement au vidage sans nouvelle lecture SD. */
.macro MOTO_ONE_BYTE poll,reject,single,spi_error,checks,with_spi
\poll:
    MOTO_SELECT \poll,\reject
    .if \with_spi
    in r23,SPSR_IO
    sbrs r23,7
    rjmp \spi_error
    in r20,SPDR_IO
    out SPDR_IO,r24
    .endif
    .rept \checks
    sbic PINB_IO,0
    rjmp \single
    .endr
    out DDRD_IO,r1
    out PORTD_IO,r1
    rjmp .Lerror5
\reject:
    out PORTD_IO,r1
    rjmp \poll
.endm
/* ABI GCC : (r25:r24 = base FIFO, r23:r20 = nombre de secteurs).
 * X lit le FIFO, Z l'ecrit ; seuls les octets faibles tournent modulo 256.
 * r12..r16 sont sauvegardes. Interruptions deja masquees par setup().
 * Le retour r24 vaut 0 (OK), 5 (FIFO), ou 6 (protocole/SPI). */
streamWordsAsm:
    push r12
    push r13
    push r14
    push r15
    push r16
    movw r26,r24
    movw r30,r24
    movw r12,r20
    movw r14,r22
    ldi r24,255
    ldi r16,1
/* Le CMD18 est deja lance dans ReadFile(). Ignorer les FF de garde
 * jusqu'au premier marqueur de secteur FE. Toute autre valeur est une erreur. */
.Ltoken0:
    TAKE
    cpi r20,254
    breq .Lstart
    cpi r20,255
    breq .Ltoken0
    rjmp .Lerror6
/* Amorcage sur le premier secteur : huit octets de donnees charges
 * avant d'autoriser la premiere lecture Thomson. Le SPI est relance a
 * chaque TAKE, de sorte qu'un neuvieme transfert est deja en vol. */
.Lstart:
    ldi r21,5
    /* Eight bytes at startup; never reject D8 during this initial fill. */
.Linitial_fill:
    TAKE
    PUSH_DATA
    cpi r30,8
    brne .Linitial_fill
    rjmp .Lprepare

/* Hot DATA path: reserve a batch without crossing a page boundary.
 * Hold first SPI byte in r20 until after the width decision; this moves
 * three cycles of FIFO work away from the single-byte release path. */
/* Chemin DATA rapide : reserve suffisante, pas de fin de page imminente.
 * r18 est deja pret pour le premier cycle ; r19 pour le second.
 * La largeur du transfert est deduite de la duree de D8 bas. */
.Lfast_poll:
    MOTO_SELECT .Lfast_poll,.Lfast_poll_reject
    in r23,SPSR_IO
    sbrs r23,7
    rjmp .Lfast_error
    in r20,SPDR_IO
    out SPDR_IO,r24
    .rept MOTO_CHECKS
    sbic PINB_IO,0
    rjmp .Lfast_single
    .endr
    out PORTD_IO,r19
    PUSH_DATA
/* Lecture 16 bits : D8 reste bas pour les deux cycles du Thomson.
 * Attendre sa remontee AVANT de desactiver DDRD et de vider PORTD. */
.Lfast_wait:
    sbis PINB_IO,0
    rjmp .Lfast_wait
    out DDRD_IO,r1
    out PORTD_IO,r1
    TAKE
    PUSH_DATA
    inc r26
    inc r26
    dec r22
    breq .Lfast_prepared
    rjmp .Lfast_extra
/* Lecture 8 bits : D8 remonte avant la presentation de r19.
 * Liberer le bus immediatement ; un seul octet est consomme du FIFO. */
.Lfast_single:
    out DDRD_IO,r1
    out PORTD_IO,r1
    PUSH_DATA
    inc r26
    dec r22
    breq .Lfast_prepared
/* Preparer un octet supplementaire pendant le transfert SPI en cours.
 * r25 evolue de +1 net et la nouvelle paire r18/r19 est prechargee. */
.Lfast_extra:
    /* The final SPI byte is still in flight. Its FIFO slot is reserved.
     * Net occupancy is previous occupancy + 1, exactly. Prefetch
     * and next quota overlap the final transfer. */
    inc r25
    ld r18,X
    inc r26
    ld r19,X
    dec r26
    ldi r22,1
    cpi r25,255
    breq 1f
    inc r22
1:
    TAKE
    PUSH_DATA
    cpi r30,253
    brsh .Lslow_poll
    rjmp .Lfast_poll
/* No extra byte: full FIFO remains full, r25 is unchanged. */
/* Quota epuise : aucun nouvel octet reserve. Le FIFO demeure plein,
 * le prochain passage reutilise une paire r18/r19 du meme tampon. */
.Lfast_prepared:
    ld r18,X
    inc r26
    ld r19,X
    dec r26
    ldi r22,1
/* Ne pas entrer dans le chemin rapide pres du retour de page 256 o :
 * les changements DATA -> CRC sont traites par le chemin lent. */
.Lfast_dispatch:
    cpi r30,253
    brsh .Lslow_poll
    rjmp .Lfast_poll
.Lfast_error:
    rjmp .Learly_error

/* One transaction. The first SPI byte is taken AFTER presenting the first
 * byte, not after presenting the second. Three probes after SPI capture;
 * six in the drain without SPI. No waiting on SPI with bus driven. */
    MOTO_ONE_BYTE .Lslow_one_poll,.Lslow_one_reject,.Lsingle,.Learly_error,MOTO_CHECKS,1
/* General slow entry: r25 is nonzero and reflects actual occupancy. */
/* Chemin lent generique : verifier la quantite d'octets PREAVALABLEMENT
 * a la selection du Thomson. Sinon r19 pourrait contenir une vieille donnee. */
.Lpoll:
    cpi r25,2
    brlo .Lslow_one_poll
/* Direct entries from fast DATA and .Lprepare have r25 >= 2. */
/* Deux octets disponibles : meme chronogramme D8/PORTD que le chemin
 * rapide, mais traitement explicite de la phase DATA, CRC ou TOKEN ensuite. */
.Lslow_poll:
    MOTO_SELECT .Lslow_poll,.Lslow_poll_reject
    in r23,SPSR_IO
    sbrs r23,7
    rjmp .Learly_error
    in r20,SPDR_IO
    out SPDR_IO,r24
    .rept MOTO_CHECKS
    sbic PINB_IO,0
    rjmp .Lsingle
    .endr
    out PORTD_IO,r19
    inc r26
    inc r26
/* Fin du deuxieme cycle d'une lecture 16 bits dans le chemin lent.
 * On ne libere DDRD que lorsque D8 est redevenu haut. */
.Lword_wait:
    sbis PINB_IO,0
    rjmp .Lword_wait
    out DDRD_IO,r1
    out PORTD_IO,r1
    rjmp .Lconsume
/* Chemin 8 bits : liberer le bus avant d'actualiser les pointeurs. */
.Lsingle:
    out DDRD_IO,r1
    out PORTD_IO,r1
    inc r26
/* DATA : r21=5 puis 4 pour deux moities successives de 256 octets.
 * L'augmentation de r30 dans PUSH_DATA fixe Z de SREG au retour a zero :
 * BRNE teste CET indicateur ; a la limite de page on decremente la phase.
 * CRC : r21=3 (premier octet), puis 2 (second octet). */
.Lconsume:
    cpi r21,4
    brlo .Lprotocol
    PUSH_DATA
    brne .Lprepare
    dec r21
    rjmp .Lprepare
/* Trames de secteur : ignorer les deux octets CRC transmis par SD ;
 * ne jamais les publier dans les 512 octets de donnees visibles au Thomson. */
.Lprotocol:
    cpi r21,3
    breq .Lcrc1
    cpi r21,2
    breq .Lcrc2
    rjmp .Lerror6
.Lcrc1:
    dec r21
    rjmp .Lprepare_slow
/* Fin de secteur. Compteur 32 bits en r12:r15, traite du poids faible
 * vers le poids fort. SUB puis SBC prolongent C et Z sur les quatre octets :
 * BREQ suit immediatement le dernier SBC et vaut vrai si compteur == 0. */
.Lcrc2:
    sub r12,r16
    sbc r13,r1
    sbc r14,r1
    sbc r15,r1
    breq .Ldone
    dec r21
    rjmp .Lprepare_token
/* Recalculer l'occupation depuis les seuls octets faibles des
 * pointeurs circulaires, et precharger les octets presents. */
.Lprepare_slow:
    mov r25,r30
    sub r25,r26
    breq .Lempty
    ld r18,X
    inc r26
    ld r19,X
    dec r26
    rjmp .Lpoll

/* Calculate quota before waiting for D8. At most one extra useful byte. */
/* Point commun de preparation : r25=(Z-X) modulo 256, un emplacement
 * laisse libre pour distinguer FIFO plein de FIFO vide (capacite 255 o).
 * La geometrie de lecture rapide depend de la position de Z dans la page. */
.Lprepare:
    mov r25,r30
    sub r25,r26
    breq .Lempty
    ld r18,X
    inc r26
    ld r19,X
    dec r26
    ldi r22,1
    cpi r25,255
    breq .Lquota_ready
    inc r22
.Lquota_ready:
    cpi r25,2
    brlo .Lslow_one
    cpi r21,4
    brlo .Lslow
    cpi r30,253
    brsh .Lslow
    rjmp .Lfast_poll
.Lslow:
    rjmp .Lslow_poll
.Lslow_one:
    rjmp .Lslow_one_poll
/* Plus d'octet disponible : si la DERNIERE page est entierement
 * transmise, finir seulement les CRC ; sinon retourner l'erreur FIFO 5. */
.Lempty:
    /* If final DATA consumed, complete remaining CRC without further reads.
     * Otherwise insufficient reserve. */
    mov r23,r12
    cpi r23,1
    breq 1f
    rjmp .Lerror5
1:
    mov r23,r13
    or r23,r14
    or r23,r15
    breq 1f
    rjmp .Lerror5
1:
    cpi r21,3
    breq .Llast_crc1
    cpi r21,2
    breq 1f
    rjmp .Lerror5
1:
    rjmp .Llast_crc2
/* Fin de fichier : vider le CRC qui subsiste sans attendre de D8. */
.Llast_crc1:
    TAKE
.Llast_crc2:
    TAKE
/* Le dernier TAKE a deja demarre un transfert SPI additionnel.
 * Attendre SPIF avant de quitter le streaming et d'envoyer CMD12. */
.Ldone:
    /* TAKE already launched one extra transfer, finish before CMD12. */
.Lfinish_wait:
    in r23,SPSR_IO
    sbrs r23,7
    rjmp .Lfinish_wait
    in r20,SPDR_IO
    rjmp .Ldrain_prepare
    MOTO_ONE_BYTE .Ldrain_one_poll,.Ldrain_one_reject,.Ldrain_single,.Learly_error,MOTO_DRAIN_CHECKS,0
/* Derniers octets encore en attente dans le FIFO : ils doivent
 * etre servis au Thomson, mais plus aucun transfert SPI n'est lance. */
.Ldrain_prepare:
    mov r25,r30
    sub r25,r26
    breq .Lok
    ld r18,X
    inc r26
    ld r19,X
    dec r26
.Ldrain_dispatch:
    cpi r25,2
    brlo .Ldrain_one_poll
/* Vidage en mode 16 bits sans activite SPI. La sortie r19 ne doit
 * etre activee que si au moins deux octets sont toujours disponibles. */
.Ldrain_poll:
    MOTO_SELECT .Ldrain_poll,.Ldrain_poll_reject
    .rept MOTO_DRAIN_CHECKS
    sbic PINB_IO,0
    rjmp .Ldrain_single
    .endr
    out PORTD_IO,r19
.Ldrain_wait:
    sbis PINB_IO,0
    rjmp .Ldrain_wait
    out DDRD_IO,r1
    out PORTD_IO,r1
    inc r26
    inc r26
    rjmp .Ldrain_prepare
/* Vidage en mode 8 bits : decrement logique d'un octet et
 * retour a la preparation des octets restants. */
.Ldrain_single:
    out DDRD_IO,r1
    out PORTD_IO,r1
    inc r26
    rjmp .Ldrain_prepare
/* Erreur dans la partie sensible : remettre le bus en haute impedance
 * et supprimer ses pull-ups avant de retourner le code d'erreur. */
.Learly_error:
    out DDRD_IO,r1
    out PORTD_IO,r1
/* Code 6 : marqueur de secteur invalide ou transfert SPI indisponible. */
.Lerror6:
    ldi r24,6
    rjmp .Lreturn
/* Code 5 : FIFO incapable de fournir les octets de la lecture demandee. */
.Lerror5:
    ldi r24,5
    rjmp .Lreturn
/* Fichier termine, FIFO vide : retour 0. */
.Lok:
    clr r24
/* Restaurer les registres callee-saved AVR-GCC en ordre inverse.
 * RET rend le code de statut dans r24. */
.Lreturn:
    pop r16
    pop r15
    pop r14
    pop r13
    pop r12
    ret
/* TOKEN has its own poll, so the second SPI transfer can be started
 * immediately after releasing the bus, without the DATA/CRC dispatch.
 * First FE terminates TOKEN, irrespective of its position in the batch.
 * Two raw bytes for a single read, three for a word; no FIFO writes. */
    MOTO_ONE_BYTE .Ltok_one_poll,.Ltok_one_reject,.Ltok_single,.Ltok_spi_error,MOTO_CHECKS,1
/* Entre deux secteurs : ne jamais mettre les FF d'attente ni FE dans
 * le FIFO. Le protocole est pilote ici, sans ajout de cycles morts. */
.Lprepare_token:
    mov r25,r30
    sub r25,r26
    brne 1f
    rjmp .Lerror5
1:
    ld r18,X
    inc r26
    ld r19,X
    dec r26
.Ltok_dispatch:
    cpi r25,2
    brlo .Ltok_one_poll
/* Chemin TOKEN : accepter une selection 8 ou 16 bits, tout en lisant
 * de nouveaux octets SD en parallele de la presentation des donnees. */
.Ltok_poll:
    MOTO_SELECT .Ltok_poll,.Ltok_poll_reject
    in r23,SPSR_IO
    sbrs r23,7
    rjmp .Ltok_spi_error
    in r20,SPDR_IO
    out SPDR_IO,r24
    .rept MOTO_CHECKS
    sbic PINB_IO,0
    rjmp .Ltok_single
    .endr
    out PORTD_IO,r19
    inc r26
    inc r26
    ldi r22,2
.Ltok_wait:
    sbis PINB_IO,0
    rjmp .Ltok_wait
    out DDRD_IO,r1
    out PORTD_IO,r1
/* Inspecter le resultat SPI apres service GPIO.
 * FF = attente du prochain secteur ; FE = marqueur de donnees.
 * Aucun de ces octets n'est transmis au Thomson. */
.Ltok_process:
    cpi r20,255
    brne .Ltok_fe
    TAKE
    cpi r20,255
    brne .Ltok_fe
    /* Dispatch guarantees r25 >= width; only zero needs testing. */
    sub r25,r22
    breq .Ltok_empty
    ld r18,X
    inc r26
    ld r19,X
    dec r26
    cpi r22,2
    brne .Ltok_dispatch
    TAKE
    cpi r20,255
    breq .Ltok_dispatch
    cpi r20,254
    brne .Ltok_bad
    ldi r21,5
    rjmp .Lpoll
/* Le marqueur FE annonce la premiere donnee du bloc suivant.
 * Revenir a l'etat DATA, sans attente inter-secteur obligatoire. */
.Ltok_fe:
    cpi r20,254
    brne .Ltok_bad
    /* Dispatch guarantees r25 >= width; only zero needs testing. */
    sub r25,r22
    breq .Ltok_empty
    ld r18,X
    inc r26
    ld r19,X
    dec r26
    ldi r21,5
    rjmp .Lpoll
/* TOKEN avec selection 8 bits : un seul octet consomme du FIFO. */
.Ltok_single:
    out DDRD_IO,r1
    out PORTD_IO,r1
    inc r26
    ldi r22,1
    rjmp .Ltok_process
/* Protocole TOKEN actif sans donnee FIFO exploitable : erreur 5. */
.Ltok_empty:
    rjmp .Lerror5
/* Jeton SD inattendu : erreur de protocole 6. */
.Ltok_bad:
    rjmp .Lerror6
.Ltok_spi_error:
    rjmp .Learly_error
/* Refus de selection : DDRD n'a pas ete active, vider PORTD
 * (pas de pull-up persistant) et reprendre le sondage D8. */
.Lfast_poll_reject:
    out PORTD_IO,r1
    rjmp .Lfast_poll
.Lslow_poll_reject:
    out PORTD_IO,r1
    rjmp .Lslow_poll
.Ldrain_poll_reject:
    out PORTD_IO,r1
    rjmp .Ldrain_poll
.Ltok_poll_reject:
    out PORTD_IO,r1
    rjmp .Ltok_poll
.size streamWordsAsm,.-streamWordsAsm
