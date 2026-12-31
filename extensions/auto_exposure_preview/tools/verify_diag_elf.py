#!/usr/bin/env python3
"""Fail-closed diagnostic payload layout check; no stock firmware modification."""
import argparse
import struct
from pathlib import Path
BASE=0x7BD96220
LIMIT=0x7BD9B800
EM_MN10300=89

def validate(elf,raw):
    if len(elf)<52 or elf[:7]!=b"\x7fELF\x01\x01\x01":
        raise ValueError("expected little-endian ELF32")
    h=struct.unpack_from("<HHIIIIIHHHHHH",elf,16)
    typ,machine,version,entry,phoff,shoff,flags,ehsize,phsize,phnum,shsize,shnum,shstrndx=h
    if (typ,machine,version,entry,ehsize)!=(2,EM_MN10300,1,BASE,52):
        raise ValueError("wrong executable type, machine or entry address")
    if shsize!=40 or shnum==0 or shoff+shnum*shsize>len(elf):
        raise ValueError("invalid section table")
    if len(raw)==0 or len(raw)>LIMIT-BASE:
        raise ValueError("raw payload exceeds reserved RAM")
    mapped=[]
    for i in range(shnum):
        _,kind,sflags,addr,off,size,_,_,_,_=struct.unpack_from("<10I",elf,shoff+i*40)
        if not(sflags&2) or not size: continue
        if kind==8: raise ValueError("nonempty NOLOAD/BSS section")
        if not BASE<=addr<addr+size<=LIMIT or off+size>len(elf):
            raise ValueError("allocated section outside reserved RAM/file")
        if addr-BASE+size>len(raw) or raw[addr-BASE:addr-BASE+size]!=elf[off:off+size]:
            raise ValueError("objcopy output and ELF section differ")
        mapped.append((addr,addr+size))
    if not mapped or min(a for a,b in mapped)!=BASE or max(b for a,b in mapped)!=BASE+len(raw):
        raise ValueError("raw payload placement mismatch")
    if not any(a<=entry<b for a,b in mapped): raise ValueError("entry section missing")
    return {"entry":hex(entry),"payload_bytes":len(raw),"reserved_bytes":LIMIT-BASE}
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("elf",type=Path);p.add_argument("raw",type=Path)
    a=p.parse_args()
    try: print("Verified layout:",validate(a.elf.read_bytes(),a.raw.read_bytes()))
    except (ValueError,OSError,struct.error) as e: p.exit(1,f"Refusing: {e}\n")
if __name__=="__main__":main()
