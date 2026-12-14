"""Compile the desktop document glyph to a multiresolution Windows icon."""
import struct
from pathlib import Path
from math import hypot
pack=lambda fmt,*a: struct.pack('<'+fmt,*a)
def glyph(x,y):
    if hypot(max(0,abs(x-16)-9),max(0,abs(y-16)-9))>6: return (0,0,0,0)
    color=(17,81,144)
    if 8<=x<24 and 5<=y<27 and x-y<=13:
        color=(251,253,255)
        if x>=18 and y<11: color=(143,199,248)
        if 11<=x<21 and (13<=y<15 or 17<=y<19 or (21<=y<23 and x<17)): color=(17,81,144)
    if (x-23)**2+(y-23)**2<31: color=(20,166,141)
    if abs(y-abs(x-22)*-1-25)<1 and 19<=x<=26: color=(255,255,255)
    return (*color[::-1],255)
def bitmap(n):
    buf=bytearray()
    for y in reversed(range(n)):
        for x in range(n):
            samples=[glyph(32*(x+(i+.5)/4)/n,32*(y+(j+.5)/4)/n) for i in range(4) for j in range(4)]
            buf.extend(sum(a)//16 for a in zip(*samples))
    return pack('IiiHHIIiiII',40,n,2*n,1,32,0,len(buf),0,0,0,0)+buf+bytes(n*((n+31)//32)*4)
sizes=[16,24,32,48,64]
head=pack('HHH',0,1,len(sizes))
data=b''
for n in sizes:
    b=bitmap(n)
    head+=pack('BBBBHHII',n,n,0,0,1,32,len(b),6+16*len(sizes)+len(data))
    data+=b
Path('apps/windows/app.ico').write_bytes(head+data)
