# Intégration matérielle

## Configuration

- Arduino Pro Mini avec ATmega328P à **16 MHz**.
- Module carte SD compatible avec le câblage SPI utilisé par le firmware de Daniel.
- Bus de données Thomson relié à Arduino D0–D7 (PORTD).
- Signal de sélection SDSTREAM D8 relié à Arduino PB0.
- A0 n'est plus pris en compte par le 74LS133 : les deux adresses successives se décodent comme une sélection continue.
- D9 n'est pas utilisé ; ni E ni R/W ne sont recâblés.

**Modification matérielle :** ne pas laisser l'entrée A0 du décodeur flottante ; la raccorder à l'état logique attendu par le décodage, d'après le schéma de l'extension. Effectuer l'opération hors tension.

Le simulateur suppose une sélection continue de 32 cycles AVR pour les lectures 16 bits (cas A). Le firmware commande PORTD et DDRD pour servir successivement les deux octets. L'absence de contention, les marges de montée/descente de D8 et la compatibilité des niveaux doivent être vérifiées sur l'extension réelle.

## Limites fonctionnelles

- Préremplissage initial : 8 octets ; les premières lectures doivent commencer après cet amorçage.
- FIFO : 256 octets physiques, 255 utiles.
- Une latence SD qui épuise effectivement le FIFO peut provoquer un retour d'erreur 5 ; le Thomson n'a pas de mécanisme de reprise de la lecture interrompue.
- La chaîne FAT n'est pas suivie pendant le streaming CMD18 ; les fichiers doivent être physiquement contigus.
- Les validations simavr ne sont pas des mesures physiques d'un matériel Thomson/SDSTREAM.
