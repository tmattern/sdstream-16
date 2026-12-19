#!/usr/bin/env python3
"""Create a minimal, sparse FAT16 superfloppy + deterministic contiguous .SD stream.
No external tools or libraries. The exact SD sectors are known to the harness.
"""
import argparse
from pathlib import Path
import struct

BYTES_PER_SECTOR = 512
SECTORS = 32768
FAT_START = 1
FAT_SECTORS = 32
ROOT = FAT_START + FAT_SECTORS   # 33
DATA = ROOT + 2                 # 35
SECTORS_PER_CLUSTER = 4

def put16(b, i, v): struct.pack_into('<H', b, i, v)
def put32(b, i, v): struct.pack_into('<I', b, i, v)

def create(card: Path, expected: Path, blocks: int):
    if not 1 <= blocks <= 1000:
        raise ValueError('blocks must be 1..1000')
    boot = bytearray(512)
    boot[:3] = b'\xeb\x3c\x90'
    boot[3:11] = b'SDSTREAM'
    put16(boot, 11, 512)
    boot[13] = SECTORS_PER_CLUSTER
    put16(boot, 14, 1)
    boot[16] = 1
    put16(boot, 17, 32)
    put16(boot, 19, SECTORS)
    boot[21] = 0xf8
    put16(boot, 22, FAT_SECTORS)
    put16(boot, 24, 32)
    put16(boot, 26, 64)
    boot[54:62] = b'FAT16   '
    boot[510:512] = b'\x55\xaa'
    contents = bytes((i*37 + (i // 512)*19) & 255 for i in range(blocks*512))
    root = bytearray(512)
    root[:11] = b'TEST    SD '
    root[11] = 0x20
    put16(root, 26, 2)
    put32(root, 28, len(contents))
    fat=bytearray(FAT_SECTORS*512)
    put16(fat,0,0xfff8); put16(fat,2,0xffff)
    clusters=(blocks+SECTORS_PER_CLUSTER-1)//SECTORS_PER_CLUSTER
    for n in range(clusters): put16(fat,4+2*n, 0xffff if n==clusters-1 else 3+n)
    card.parent.mkdir(parents=True,exist_ok=True)
    expected.parent.mkdir(parents=True,exist_ok=True)
    with card.open('wb') as f:
        f.truncate(SECTORS * 512)
        f.seek(0);f.write(boot)
        f.seek(FAT_START*512);f.write(fat)
        f.seek(ROOT*512);f.write(root)
        f.seek(DATA*512);f.write(contents)
        f.seek((DATA+blocks)*512);f.write(b'\xff'*512) # post-file tail permits CMD12
    expected.write_bytes(contents)
    print(f'{blocks} blocs, LBA {DATA}, {len(contents)} octets, image {card}')

if __name__ == '__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--blocks',type=int,default=3)
    p.add_argument('--card',type=Path,default=Path('card.img'))
    p.add_argument('--expected',type=Path,default=Path('expected.bin'))
    a=p.parse_args();create(a.card,a.expected,a.blocks)
