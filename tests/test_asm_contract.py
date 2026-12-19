"""Audit minimal reproductible des branchements SREG du noyau fourni.

On examine le source, pas le binaire après expansion des macros ; la macro
PUSH_DATA est connue pour se terminer par `inc r30`. SBIC/SBIS sont exclus :
ils testent un bit d'E/S directement et ne consomment pas SREG.
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
ASM = ROOT / "firmware" / "word_fifo" / "stream.S"
BRANCH = re.compile(r"^(br(?:eq|ne|lo|sh|cs|cc|mi|pl|ge|lt|vc|vs|ts|tc|ie|id))\b", re.I)
SET_FLAGS = {"cpi", "cp", "cpc", "sub", "subi", "sbc", "sbci", "add", "adc",
             "inc", "dec", "or", "ori", "and", "andi", "eor", "tst", "clr",
             "com", "neg", "lsl", "lsr", "asr", "rol", "ror", "adiw", "sbiw"}

class TestAsmSREG(unittest.TestCase):
    def test_conditionals_follow_flag_producer(self):
        previous = None
        branches = 0
        for number, line in enumerate(ASM.read_text(encoding="utf-8").splitlines(), 1):
            statement = line.split(";", 1)[0].strip()
            if not statement or statement.startswith(("*", "/*", "//", ".")) or statement.endswith(":"):
                continue
            op = statement.split()[0].lower()
            if BRANCH.match(op):
                branches += 1
                self.assertIn(previous, SET_FLAGS, f"ligne {number} : {op} après {previous}")
            # PUSH_DATA est une macro finissant par INC r30, qui produit SREG.
            previous = "inc" if op == "push_data" else op
        self.assertEqual(branches, 36)

    def test_critical_interfaces(self):
        src = ASM.read_text(encoding="utf-8")
        self.assertIn(".global streamWordsAsm", src)
        self.assertIn("#define PINB_IO 3", src)
        self.assertIn("#define DDRD_IO 10", src)
        self.assertIn("#define PORTD_IO 11", src)
        self.assertIn("#define SPDR_IO 46", src)
        self.assertIn("cpi r30,8\n    brne .Linitial_fill", src)

if __name__ == "__main__":
    unittest.main()
