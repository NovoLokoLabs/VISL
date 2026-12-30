# pack.py out: what VISL's payload carries for the phone: names.h (places and keys) and abc.bin (A-Z 0-9 for icons, 64 x 64 points of 4 bits)
import sys,os
sys.path.insert(0,'layout'); from phonekit import framework,picture
from PIL import Image,ImageDraw,ImageFont
o=sys.argv[1]; b=open(o+'/rbf/screen.rbf','rb').read(); assert b.count(b'Vislapp0_')==1
c=open(o+'/plain/rbf/screen.rbf','rb').read(); assert c.count(b'Vislapp0_')==1
g=framework.GLYPHS[:framework.NTINT]
open(o+'/names.h','w').write('#pragma once\n#define PHONE_ROOT %d\n#define PHONE_ROOT_PLAIN %d\n#define PHONE_PIC 0x%016xull\n#define PHONE_GLYPH %d\n#define PHONE_KEYS %d\nstatic const char *const PHONE_KEY[PHONE_KEYS] = { %s };\n'%(b.index(b'Vislapp0_'),c.index(b'Vislapp0_'),picture.key('radio_mudclub'),g.index('APP_ICON_CONTACTS_SMALL'),len(g),', '.join('"0x%X"'%picture.key(n) for n in g)))
f=ImageFont.truetype(os.environ.get('VISL_FONT','C:/Windows/Fonts/segoeuib.ttf'),72); out=bytearray()
for c in 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789':
    im=Image.new('L',(64,64),0); ImageDraw.Draw(im).text((32,32),c,font=f,fill=255,anchor='mm') ; p=[(v*15+127)//255 for v in im.getdata()]
    out+=bytes(p[i]|p[i+1]<<4 for i in range(0,4096,2))
open(o+'/abc.bin','wb').write(out)
