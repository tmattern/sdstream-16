import sys
import tempfile
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from make_card import create

class TestFAT16(unittest.TestCase):
    def test_sizes_and_layout(self):
        for blocks in (1,2,3,21,30,257):
            with tempfile.TemporaryDirectory() as d:
                card=Path(d)/'card.img'
                data=Path(d)/'expected.bin'
                create(card,data,blocks)
                with card.open('rb') as f:
                    boot=f.read(512)
                    self.assertEqual(boot[510:512],b'\x55\xaa')
                    self.assertEqual(boot[13],4)
                    f.seek(33*512)
                    root=f.read(32)
                    self.assertEqual(root[:11],b'TEST    SD ')
                    self.assertEqual(int.from_bytes(root[28:32],'little'),blocks*512)
                    f.seek(35*512)
                    self.assertEqual(f.read(blocks*512),data.read_bytes())
                self.assertEqual(card.stat().st_size,32768*512)
if __name__ == '__main__': unittest.main()
