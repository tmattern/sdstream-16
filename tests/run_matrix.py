#!/usr/bin/env python3
"""Run selected case-A experiments and save a machine-readable CSV summary."""
import argparse
import csv
import itertools
from pathlib import Path
import subprocess
import sys

ROOT=Path(__file__).resolve().parent.parent

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--elf',type=Path,required=True)
    p.add_argument('--blocks',type=int,default=3)
    p.add_argument('--loops',type=int,default=1)
    p.add_argument('--phases',type=int,default=3,help='number of AVR phases, 1..16')
    p.add_argument('--ff',type=int,nargs='+',default=[8,32,128])
    p.add_argument('--program',nargs='+',default=['byte','word','mixed','triplets'])
    p.add_argument('--out',type=Path,default=ROOT/'results'/'caseA.csv')
    a=p.parse_args()
    if not 1<=a.phases<=16: p.error('--phases must be 1..16')
    a.out.parent.mkdir(parents=True,exist_ok=True)
    card=a.out.parent/'card.img';expected=a.out.parent/'expected.bin'
    subprocess.run([sys.executable,str(ROOT/'tests'/'make_card.py'),'--blocks',str(a.blocks),'--card',str(card),'--expected',str(expected)],check=True)
    rows=[]
    for program,ff,phase in itertools.product(a.program,a.ff,range(a.phases)):
        cmd=[str(ROOT/'sdstream-sim-16bit'),'--elf',str(a.elf.resolve()),'--card',str(card),
             '--expected',str(expected),'--loops',str(a.loops),'--program',program,'--ff',str(ff),'--phase',str(phase)]
        r=subprocess.run(cmd,capture_output=True,text=True)
        row={'program':program,'ff':ff,'phase':phase,'ok':int(r.returncode==0),
             'status':r.stdout.strip().replace('\n',' '),'error':r.stderr.strip().replace('\n',' ')}
        rows.append(row)
        print(('PASS' if row['ok'] else 'FAIL'),program,'FF',ff,'phase',phase,flush=True)
        with a.out.open('w',newline='') as f:
            w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
    ok=sum(r['ok'] for r in rows)
    print(f'{ok}/{len(rows)} PASS : {a.out}')
    sys.exit(0 if ok==len(rows) else 1)
if __name__=='__main__':main()
