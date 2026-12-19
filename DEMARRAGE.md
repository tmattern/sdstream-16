# Démarrage et validation

À la racine du dépôt (sans étape d'import de firmware) :

```sh
brew install arduino-cli simavr libelf pkg-config
arduino-cli core update-index
arduino-cli core install arduino:avr@1.8.8

bash scripts/test.sh
bash scripts/stress.sh
```

- `scripts/test.sh` compile les tests hôtes, le banc simavr et le vrai firmware AVR puis simule une lecture de 3 secteurs.
- `scripts/stress.sh` génère une carte FAT16 de 21 secteurs et parcourt quatre profils de lectures, quatre nombres de FF et seize déphasages. Deux lectures successives sont simulées dans chaque scénario.
- Le résultat de la campagne est enregistré dans `results/caseA.csv` et doit indiquer `256/256 PASS`.
- Pour l'ancien cas `FF=0`, utiliser `bash scripts/ff0.sh` pour obtenir les journaux détaillés.

Commande Git après décompression :

```sh
git init
git add .
git commit -m "SDSTREAM 8/16 bits : firmware, simulateur et documentation"
```

Les fichiers compilés (`build/`, `sdstream-sim-16bit`, `tests/test_card`, `tests/test_schedule`), les cartes virtuelles et les traces sont exclus par `.gitignore`.
