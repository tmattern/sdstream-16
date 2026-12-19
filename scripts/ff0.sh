#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
if [[ ! -x sdstream-sim-16bit || ! -f build/word_fifo.ino.elf ]]; then
  echo "Compiler le banc et le firmware d'abord (bash scripts/test.sh)" >&2
  exit 2
fi
mkdir -p results
python3 tests/make_card.py --blocks 21 --card results/card.img --expected results/expected.bin
fail=0
for ff in 0 1 2 4 8; do
  echo "========== FF=$ff =========="
  if ./sdstream-sim-16bit \
    --elf build/word_fifo.ino.elf \
    --card results/card.img --expected results/expected.bin \
    --program mixed --ff "$ff" --phase 0 --loops 2 --diagnose \
    >"results/ff${ff}.stdout" 2>"results/ff${ff}.stderr"; then
    echo "PASS FF=$ff"
  else
    echo "FAIL FF=$ff"
    fail=1
  fi
  tail -n 1 "results/ff${ff}.stdout" || true
  grep -m 1 -E 'FAIL DATA|FAIL CMD12|FAIL PINB|FAIL WAIT|FAIL BUS|FAIL PREFILL' "results/ff${ff}.stderr" || true
  echo "Détails dans results/ff${ff}.stderr"
done
exit "$fail"
