#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
if ! command -v arduino-cli >/dev/null 2>&1; then
  echo "ERREUR: arduino-cli absent. Voir README.md" >&2
  exit 2
fi
make test
make
mkdir -p build results
arduino-cli compile --fqbn arduino:avr:pro:cpu=16MHzatmega328 \
  --output-dir "$ROOT/build" "$ROOT/firmware/word_fifo"
if command -v avr-nm >/dev/null 2>&1; then
  avr-nm "$ROOT/build/word_fifo.ino.elf" | grep -q streamWordsAsm || { 
    echo "ERREUR: streamWordsAsm absent de l'ELF" >&2; exit 1;
  }
fi
python3 tests/make_card.py --blocks 3 \
  --card results/card.img --expected results/expected.bin
./sdstream-sim-16bit \
  --elf build/word_fifo.ino.elf \
  --card results/card.img --expected results/expected.bin \
  --program mixed --ff 32 --phase 0 --loops 1 --diagnose
printf '\nPREMIER TEST PASS : enchaîner avec bash scripts/stress.sh\n'
