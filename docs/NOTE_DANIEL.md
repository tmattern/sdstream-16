# Note technique — Daniel Coulom

Ce dépôt contient le firmware SDSTREAM modifié pour servir des accès simples (8 bits) et doubles (16 bits), tout en conservant le plus possible la structure originale du sketch Arduino et la gestion SD/FAT.

## Organisation et modifications

- `firmware/word_fifo/word_fifo.ino` : base du firmware original, avec un tampon de données aligné sur 256 octets et un appel à la routine assembleur.
- `firmware/word_fifo/stream.S` : routine AVR autonome assurant l'anticipation SPI, le FIFO, les phases DATA/CRC/TOKEN et les accès GPIO sensibles au temps.
- `src/`, `tests/`, `scripts/` : banc de vérification indépendant du firmware, utilisant simavr et une carte SD FAT16 virtuelle.

## Résultat de simulation

La campagne `bash scripts/stress.sh` couvre 256 combinaisons (4 profils × 4 latences SD × 16 phases) ; chaque scénario lit deux fois 21 secteurs. Résultat rapporté par l'utilisateur : **256/256 PASS**, y compris avec zéro octet FF entre secteurs. Le correctif du banc au second CMD18 est intégré aux sources du simulateur.

## Validation sur matériel

La modification électrique prévue est limitée au décodage de A0 par le 74LS133. La sonde et/ou l'analyseur logique doit confirmer la présentation des deux octets pendant D8 bas et la libération de PORTD/DDRD après l'accès. La compilation et le test simavr ne garantissent pas à eux seuls les marges sur un Thomson réel.

Les sources Arduino proviennent du `word_fifo.zip` fourni par l’utilisateur. **Seuls des commentaires explicatifs ont été ajoutés** ; le code machine de `stream.S` est strictement identique (854 octets). Le firmware historique n’est plus dupliqué dans le dépôt. L’en-tête et la licence de Daniel sont conservés.
