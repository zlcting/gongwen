"""Check release architecture, loader requirements, embedded manifest and resource data."""
from pathlib import Path
import hashlib,struct,sys
exe=Path(sys.argv[1])
data=exe.read_bytes()
def u16(i):return struct.unpack_from('<H',data,i)[0]
def u32(i):return struct.unpack_from('<I',data,i)[0]
pe=u32(60)
assert data[:2]==b'MZ' and data[pe:pe+4]==b'PE\0\0'
assert u16(pe+4)==0x14c
opt=pe+24
assert u16(opt)==0x10b and u16(opt+68)==2
assert (u16(opt+48),u16(opt+50))<=(6,1)
assert u32(opt+96+8*13)==0 and u32(opt+96+8*14)==0
sections=[opt+u16(pe+20)+i*40 for i in range(u16(pe+6))]
def locate(addr):
    for sh in sections:
        offset=addr-u32(sh+12)
        if 0<=offset<u32(sh+16):return u32(sh+20)+offset
    raise ValueError(hex(addr))
names=set()
i=locate(u32(opt+104))
while u32(i+12):
    dll=data[locate(u32(i+12)):].split(b'\0')[0].decode().lower()
    names.add(dll)
    i+=20
assert names=={s+'.dll' for s in 'advapi32 ole32 comctl32 comdlg32 kernel32 gdi32 msvcrt shell32 user32'.split()},names
assert b'asInvoker' in data and b'GongWen.Desktop' in data
assert '公文排版助手'.encode('utf-16le') in data
assert (Path(__file__).resolve().parents[1]/'apps/windows/licenses.txt').read_bytes() in data
print('Win32 GUI x86, subsystem 6.1 or lower, user privileges; imports:',sorted(names))
print(len(data),'bytes, SHA256',hashlib.sha256(data).hexdigest())
