# Provenance et invariance du firmware

Le firmware repose sur les deux fichiers `word_fifo.ino` et `stream.S` de
l’archive `word_fifo.zip` transmise par l’utilisateur le 19 décembre 2026.
Le répertoire du **firmware historique a été supprimé** à sa demande : il
n'est pas nécessaire pour compiler ou tester le nouveau noyau 8/16 bits.

## Sources avant ajout des commentaires

| Source | Taille | SHA-256 |
| --- | ---: | --- |
| `word_fifo.ino` | 30880 o | `58c18091f5696b346369ab2d0e4c297bf428e0d22edea9120d0ee00a4512a92c` |
| `stream.S` | 10122 o | `ab21ab14d2b57805a985c34e4989286b0a146ba16617d3a8bd2b7607e94de92f` |

## Sources documentées de ce dépôt

| Source | Taille | SHA-256 |
| --- | ---: | --- |
| `firmware/word_fifo/word_fifo.ino` | 34953 o | `135cfb495ba83f72f2ab4da059371be29375b8cf772d5c37aa056f48268087ef` |
| `firmware/word_fifo/stream.S` | 16872 o | `d428c2ece017d8e24fe2d7f5f31f2d2878147a2ed776a8ac2a987d3a9f5292c8` |

Ces sommes diffèrent uniquement à cause des commentaires. L’INO conserve
les lignes exécutables et les fins de ligne CRLF. L'assembleur a été
réassemblé avec `clang-17 --target=avr -mmcu=atmega328p -c`, puis
sa section `.text` extraite avec `llvm-objcopy`. Les deux versions donnent
exactement **854 octets** et le même SHA-256 :

`034c9ad22763aa95630857ea072b76aa8e37a8bff4d4afd084ed5284951c6605`

La campagne complète simavr **256/256 PASS** avait été réalisée sur le Mac
de l’utilisateur avec le même code exécutable, avant l’ajout des commentaires.
Les tests hôtes du dépôt ont été relancés ici ; la compilation Arduino
intégrale et les 256 scénarios simavr devront être rejoués dans un
environnement disposant d’AVR-GCC et simavr.
