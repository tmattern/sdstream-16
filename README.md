# SDSTREAM — firmware mixte 8/16 bits pour Arduino Pro Mini

Extension expérimentale du [SDSTREAM de Daniel Coulom](https://dcmoto.pages-perso.free.fr/bricolage/sdstream/index.html), destinée à l'**ATmega328P 16 MHz** et à la lecture séquentielle de données par un Thomson 6809.

Le firmware reconnaît les lectures **8 bits et 16 bits** d'après la durée continue du signal D8. Il prend en charge les accès correspondant à `LDA`, `LDB`, `LDD`, `LDX`, `LDU`, `LDY` et `LDS`, dans n'importe quel ordre. Le noyau temps réel en assembleur AVR sert les données depuis une carte SD par SPI 8 MHz et FIFO circulaire, avec **8 octets préchargés**.

> **État : prototype validé en émulation, non qualifié sur matériel réel.** La campagne simavr **256/256 PASS** (quatre profils de lectures, quatre latences SD et 16 phases) a été confirmée par l'utilisateur. Les **instructions** de l’assembleur et le **code exécutable** du sketch sont inchangés : seuls des commentaires ont été ajoutés aux deux sources. Aucun binaire compilé n’est inclus.

## Contenu

```text
firmware/
  word_fifo/                 word_fifo.ino et stream.S (sources commentées)
src/                        moteur simavr, périphérique SD et ordonnanceur
tests/                      tests unitaires C/Python, image FAT16, matrice 256 cas
scripts/                     compilation et campagnes simavr
docs/                       architecture, timings, validation, provenance, matériel
.github/workflows/           CI : tests autonomes et compilation Arduino AVR
Makefile                    commandes de test et compilation
README.md                   ce fichier
LICENCE.md                  droits et attributions
```

## Démarrage rapide (macOS, Homebrew)

```sh
brew install arduino-cli simavr libelf pkg-config
arduino-cli core update-index
arduino-cli core install arduino:avr@1.8.8

make test                  # unitaires : sans Arduino ni simavr
make firmware              # firmware/word_fifo -> build/word_fifo.ino.elf/.hex
bash scripts/test.sh       # compile et simule un flux de trois secteurs
bash scripts/stress.sh     # 256 configurations, 21 secteurs × 2 boucles
```

Le banc de simulation est construit par `make`, avec `libsimavr` et `libelf`.
La compilation Arduino utilise la cible `arduino:avr:pro:cpu=16MHzatmega328`.
L'assembleur `stream.S` doit rester dans le **même dossier** que `word_fifo.ino`.

Une fois le premier essai lancé, la campagne complète écrit `results/caseA.csv` et doit finir sur `256/256 PASS`. Le banc exécute le **véritable ELF AVR**, et non un réinterpréteur simplifié de `stream.S`. Il émule la carte SD, les échanges SPI et les niveaux GPIO ; il **n'exécute pas le code du processeur Thomson**.

## Tests et commandes

| Commande | Fonction |
| --- | --- |
| `make test` | Tests du modèle SD, des séquences et de l'image FAT16 |
| `make firmware` | Compilation Arduino-CLI du firmware AVR |
| `make smoke` | Test complet court via `scripts/test.sh` |
| `make stress` | 256 scénarios : `byte`, `word`, `mixed`, `triplets` ; FF = 0, 8, 32, 128 ; phases 0–15 |
| `make ff0` | Diagnostic du passage inter-secteur sans FF d'attente et du rebouclage CMD18 |
| `make check` | Tests autonomes + simulation courte + campagne complète |
| `make clean` | Suppression des fichiers compilés et résultats temporaires |

## Matériel et principes

La seule évolution du décodage consiste à **ignorer A0 dans le 74LS133** afin que les deux adresses successives d'un chargement de mot sélectionnent le SDSTREAM de manière continue. Le logiciel surveille D8 (Arduino PB0), pilote le bus de données par PORTD/DDRD, et ne nécessite ni D9 ni interruption. La modification matérielle doit être vérifiée sur le schéma et réalisée hors tension. La continuité de sélection pendant les deux cycles est l'hypothèse du simulateur (cas A).

Le firmware conserve l'initialisation SD/FAT du programme de Daniel. Son streaming CMD18 suppose que les secteurs physiques du fichier sélectionné sont contigus : la lecture d'un fichier FAT fragmenté n'est pas prise en charge par ce mécanisme.

## Documentation

- [Guide de lecture du firmware commenté](docs/LECTURE_DU_FIRMWARE.md)
- [Architecture du firmware](docs/ARCHITECTURE.md)
- [Registres AVR et timings](docs/REGISTRES_TIMINGS.md)
- [Guide de validation](docs/VALIDATION.md)
- [Intégration matérielle et limites](docs/MATERIEL.md)
- [Note pour Daniel Coulom](docs/NOTE_DANIEL.md)
- [Provenance SHA-256 des fichiers](docs/SOURCES.md)
- [Crédits et conditions de redistribution](LICENCE.md)

## Historique de validation

Les résultats `256/256 PASS` ont été rapportés après correction d'un faux timeout de préremplissage dans le simulateur au **second CMD18 lorsque FF=0**. Le correctif fait partie de ce dépôt ; il ne modifie pas le firmware AVR. Les tests de simulation ne remplacent pas une validation des timings et de l'absence de contention sur le matériel.

## Droits

Conserver l'en-tête, les références et les conditions du firmware de Daniel Coulom. Ce code autorise l'utilisation, la modification et la diffusion gratuites, **mais interdit l'exploitation commerciale**. Voir [LICENCE.md](LICENCE.md) avant publication ; ce dépôt n'est pas présenté comme un logiciel libre sous licence OSI.
