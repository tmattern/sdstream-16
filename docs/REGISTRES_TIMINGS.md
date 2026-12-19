# Registres AVR et timings

## Registres et ports

`streamWordsAsm` utilise l'ABI AVR-GCC (ATmega328P à 16 MHz). Les ports sont adressés par les constantes du fichier `stream.S` :

| Définition | Registre AVR | Usage |
| --- | --- | --- |
| `PINB_IO = 3` | PINB | PB0, échantillonnage de la sélection D8 |
| `DDRD_IO = 10` | DDRD | Activation/désactivation de la sortie sur le bus de données |
| `PORTD_IO = 11` | PORTD | Octet présenté au Thomson |
| `SPSR_IO = 45` | SPSR | État `SPIF` du SPI |
| `SPDR_IO = 46` | SPDR | Lecture SPI et amorçage du transfert suivant |

| Registre | Rôle dans le noyau |
| --- | --- |
| `X` (`r26:r27`) | Pointeur de lecture du FIFO |
| `Z` (`r30:r31`) | Pointeur d'écriture du FIFO |
| `r18:r19` | Deux octets de sortie anticipés |
| `r20` | Dernier octet brut provenant de SPI |
| `r21` | État du protocole DATA, CRC, TOKEN, FIN |
| `r22` | Quota de données / largeur traitée |
| `r23` | Registre temporaire |
| `r24` | Valeur `$FF` pour l'amorçage SPI ; retour d'erreur à la sortie |
| `r25` | Nombre d'octets du FIFO disponibles |
| `r12`–`r15` | Nombre de secteurs restant à lire |
| `r16` | Constante 1 pour la décrémentation |

Le code préserve `r12` à `r16` selon l'ABI et restaure le bus en haute impédance sur le retour d'erreur. Le pointeur du FIFO est aligné sur une page de 256 octets et seul son octet faible est incrémenté pour le parcours circulaire.

## Timings modélisés

| Accès | D8 actif | Début de l'instruction suivante, depuis le début de la sélection |
| --- | --- | --- |
| `LDA`, `LDB` | 16 cycles AVR | 64 cycles AVR |
| `LDD`, `LDX`, `LDU` | 32 cycles AVR | 80 cycles AVR |
| `LDY`, `LDS` | 32 cycles AVR | 96 cycles AVR |

Un cycle AVR = 62,5 ns à 16 MHz. Ces durées sont celles du **modèle simavr**, pas des mesures à l'oscilloscope. La sélection D8 ne remonte pas entre les deux octets d'une lecture 16 bits.

## Branchements conditionnels

Un branchement conditionnel utilisant les indicateurs `SREG` doit exploiter ceux de l'opération qui établit la condition. Exemple présent dans le firmware :

```asm
    cpi r30,8
    brne .Linitial_fill
```

La sortie `brne .Lprepare` après `PUSH_DATA` est basée sur le Z établi par l’instruction `inc r30` **à l’intérieur de cette macro** (détection du retour de page). Les `SBIC`/`SBIS` interrogent directement un bit d’un registre d’E/S et ne dépendent pas de `SREG`. Les longues séquences du noyau s'appuient également sur les instructions de propagation de retenue (`SBC`) pour les compteurs multi-octets.

Les durées critiques ont été étudiées en simulation ; toute modification de `stream.S`, y compris un changement apparemment bénin, nécessite une nouvelle compilation et le passage de la campagne complète.
