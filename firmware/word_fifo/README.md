# Firmware AVR SDSTREAM mixte 8/16 bits

- `word_fifo.ino` : initialisation GPIO, SD et FAT, gestion du fichier et commandes CMD18/CMD12 ; conserve la structure du sketch de Daniel Coulom.
- `stream.S` : routine assembleur AVR appelée par `ReadFile()`, dédiée au streaming SPI, au FIFO et aux réponses D8/PORTD/DDRD.

Ces deux fichiers sont **commentés pour faciliter leur lecture**. Aucune instruction assembleur ni ligne exécutable du sketch n’a été modifiée : le réassemblage donne les mêmes **854 octets** pour `stream.S`. **Ne pas séparer les deux fichiers lors de la compilation Arduino.**

Depuis la racine du dépôt :

```sh
make firmware
bash scripts/test.sh
bash scripts/stress.sh
```

Voir [guide de lecture](../../docs/LECTURE_DU_FIRMWARE.md), [architecture](../../docs/ARCHITECTURE.md) et [provenance](../../docs/SOURCES.md).
