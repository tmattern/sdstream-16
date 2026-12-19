# Validation et diagnostic

## 1. Tests autonomes

```sh
make test
```

Ces tests ne nécessitent ni simavr ni Arduino CLI. Ils exercent le modèle SD, la gestion des latences et le planificateur de lectures 8/16 bits (dont les 343 triplets ordonnés).

## 2. Compilation et test de l'ELF AVR

```sh
make firmware
bash scripts/test.sh
```

`word_fifo.ino` et `stream.S` conservent le même code exécutable que les sources fournies, avec des commentaires supplémentaires ; le sketch utilise `arduino:avr:pro:cpu=16MHzatmega328` avec le cœur `arduino:avr@1.8.8`. Le simulateur lance l'ELF avec le périphérique SD virtuel, un programme de lectures mixtes et une vérification d'intégrité sur trois secteurs.

## 3. Campagne 256 scénarios

```sh
bash scripts/stress.sh
```

- Profils : `byte`, `word`, `mixed`, `triplets`.
- Latences : `FF=0`, `8`, `32`, `128`.
- Déphasages : 0 à 15.
- Deux boucles de 21 secteurs, soit 21 504 octets vérifiés par scénario.
- Sortie : `results/caseA.csv` ; résultat attendu `256/256 PASS`.

Pour le cas `FF=0` :

```sh
bash scripts/ff0.sh
```

La trace doit distinguer le compteur de données reçu depuis **chaque CMD18** pour que le préremplissage du second passage ne soit pas signalé à tort comme manquant. Cette correction est intégrée à `src/sd_card.c` et `src/runner.c`.

## Résultats et limites

L'utilisateur a exécuté la campagne avec succès sur son Mac : **256/256 PASS**. Ce résultat valide les séquences du banc simavr et la transmission du firmware sous ses hypothèses ; il ne certifie pas les marges électriques réelles, les latences de toutes les cartes SD, ni les fichiers fragmentés.

Les changements du firmware sont uniquement documentaires. `stream.S` a été réassemblé localement avec Clang AVR : **854 octets identiques**, SHA-256 du code machine inchangé. Les tests hôtes ont été exécutés. Aucune nouvelle compilation Arduino complète ni campagne simavr n’a pu être exécutée dans l’environnement de création ; relancer `make firmware` et `bash scripts/stress.sh` sur le Mac. Voir [SOURCES.md](SOURCES.md).
