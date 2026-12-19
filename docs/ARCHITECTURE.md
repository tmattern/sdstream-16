# Architecture du firmware

## Organisation

- `firmware/word_fifo/word_fifo.ino` : programme Arduino issu de la version 2026.12.03 de Daniel Coulom. Il configure le GPIO et le SPI, initialise la carte SD, consulte le système FAT, sélectionne le premier fichier puis lance `ReadFile()`.
- `firmware/word_fifo/stream.S` : boucle AVR sensible au temps, appelée comme `uint8_t streamWordsAsm(uint8_t *buffer, uint32_t blocks)` ; elle gère le FIFO, le flux SD et les présentations PORTD/DDRD.
- `src/runner.c` : banc simavr qui exécute l'ELF compilé, pilote la sélection D8 et vérifie les octets lus.
- `src/sd_card.c` : périphérique SD virtuel, CMD18/CMD12, marqueurs `$FE`, CRC et délais inter-secteurs paramétrables.

## Fonctionnement

1. La carte et le fichier sont initialisés en C++ par le programme de Daniel.
2. `ReadFile()` envoie CMD18 et amorce une lecture SPI.
3. `streamWordsAsm` attend le marqueur `$FE`, puis précharge huit octets de données dans un FIFO aligné sur 256 octets.
4. À la descente de D8, il fournit l'octet suivant au bus Thomson ; si D8 reste bas pendant le deuxième cycle mémoire, il fournit un deuxième octet sans désactiver DDRD.
5. À la remontée de D8, DDRD retourne à zéro et PORTD est nettoyé.
6. Les transferts SPI, à 8 MHz, se recouvrent avec le traitement du FIFO. Les marqueurs `$FE`, octets CRC et FF d'attente ne sont pas transmis comme données utiles.
7. À la fin des secteurs demandés, le noyau termine sa lecture et `ReadFile()` envoie CMD12 ; le programme peut recommencer une nouvelle lecture.

Le mécanisme utilise un FIFO circulaire de 256 octets (255 utiles) et conserve des octets anticipés dans des registres AVR. Le nombre d'octets préchargés au démarrage est huit. La gestion d'erreur 5 évite de présenter un deuxième octet périmé si le FIFO n'a plus de données ; une lecture devenue impossible reste une erreur et n'est pas récupérable côté Thomson.

## Traitement d'une frontière SD

Un secteur = marqueur de début `$FE` + 512 octets utiles + 2 octets CRC. Entre les secteurs, la carte peut émettre zéro ou plusieurs `$FF` d'attente. La lecture enchaîne correctement sans exigence d'un FF minimal, tant que le tampon reste alimenté.

Le programme d'origine identifie le premier fichier du répertoire, mais un CMD18 continu lit des secteurs physiques consécutifs ; les fichiers fragmentés ne sont donc pas pris en charge sans traitement additionnel.

## Format du test

Le banc modèle la sélection D8 continue (cas A) pour chaque chargement 16 bits et teste séparément les octets fort et faible. Les profils `byte`, `word`, `mixed` et `triplets` sont combinés à 0, 8, 32 ou 128 FF d'attente et 16 phases, puis répétés deux fois sur 21 secteurs.
