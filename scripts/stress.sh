#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
if [[ ! -x sdstream-sim-16bit || ! -f build/word_fifo.ino.elf ]]; then
  echo "Exécuter bash scripts/test.sh avant ce test." >&2; exit 2
fi
python3 compare_16.py \
  --elf build/word_fifo.ino.elf --blocks 21 --loops 2 --phases 16 \
  --program byte word mixed triplets \
  --ff 0 8 32 128 --out results/caseA.csv
