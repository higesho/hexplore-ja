# 訳（tr/out/*.json）とフォントから build/data.bin を作る
import json, glob, struct, os, sys
from PIL import Image, ImageDraw, ImageFont
os.chdir(os.path.dirname(os.path.abspath(__file__))+'/..')

def load_tr():
    tr={}
    for f in sorted(glob.glob('tr/out/c*.json')):
        for k,v in json.load(open(f,encoding='utf-8')).items(): tr[int(k)]=v
    fx='tr/fixes.json'
    if os.path.exists(fx):
        for k,v in json.load(open(fx,encoding='utf-8')).items():
            if v is None: tr.pop(int(k),None)   # null = 訳さず原文のまま（é などのある人名）
            else: tr[int(k)]=v
    return tr

def parse_bdf(path):
    g={}; cur=None; enc=None; rows=None; bbx=None
    for line in open(path,encoding='latin-1'):
        t=line.split()
        if not t: continue
        if t[0]=='ENCODING': enc=int(t[1])
        elif t[0]=='BBX': bbx=list(map(int,t[1:5]))
        elif t[0]=='BITMAP': rows=[]
        elif t[0]=='ENDCHAR': g[enc]=(bbx,rows); rows=None
        elif rows is not None: rows.append(int(t[0],16)<<(8*(4-len(t[0])//2)) if len(t[0])<=8 else 0)
    return g

def sjis_to_jis(c):
    a,b=c>>8,c&0xff
    a-= 0x70 if a<=0x9f else 0xb0
    a=a*2
    if b>=0x9f: b-=0x7e
    else:
        a-=1
        b-= 0x1f if b<=0x7e else 0x20
    return (a<<8)|b

def bdf_glyph(g, key, cell_h, ascent):
    """BDF の字を cell_h 行の u32（左端が bit31）にする"""
    if key not in g: return None
    (w,h,xo,yo),rows=g[key]
    out=[0]*cell_h
    top=ascent-(h+yo)
    for i,r in enumerate(rows):
        y=top+i
        if 0<=y<cell_h: out[y]=(r>>max(0,xo)) & 0xffffffff
    return out

def ttf_glyph(font, ch, cell_h, base, thr=110):
    im=Image.new('L',(40,cell_h+8),0); d=ImageDraw.Draw(im)
    d.text((1,base),ch,fill=255,font=font,anchor='ls')
    out=[]
    for y in range(cell_h):
        v=0
        for x in range(32):
            if im.getpixel((x,y))>=thr: v|=1<<(31-x)
        out.append(v)
    adv=int(round(font.getlength(ch)))
    return out,adv

def bw_of(rows):
    w=0
    for r in rows:
        for x in range(32):
            if r>>(31-x)&1: w=max(w,x+1)
    return w

def main():
    tr=load_tr()
    # 文字列（Shift_JIS）
    strs={}
    for k,v in tr.items():
        v=v.replace('〜','～')
        strs[k]=v.encode('cp932')
    codes=set()
    for b in strs.values():
        i=0
        while i<len(b):
            c=b[i]
            if (0x81<=c<=0x9f or 0xe0<=c<=0xfc) and i+1<len(b): codes.add((c<<8)|b[i+1]); i+=2
            else: i+=1
    codes=sorted(codes)
    # 小：美咲 8 ドット（Unicode の BDF）、中：東雲 16（JIS）、大：Klee One
    misaki=parse_bdf('font/misaki_gothic.bdf'); shnm=parse_bdf('font/shnmk16.bdf')
    klee=ImageFont.truetype('font/KleeOne-SemiBold.ttf',24)
    fonts=[]; missing=[]
    for kind in range(3):
        gl=[]
        for c in codes:
            ch=bytes([c>>8,c&0xff]).decode('cp932')
            if kind==0:
                rows=bdf_glyph(misaki,ord(ch),8,6)
                if rows is None and ch=='　': rows=[0]*8
                if rows is None: missing.append((kind,ch)); continue
                adv=8
            elif kind==1:
                rows=bdf_glyph(shnm,sjis_to_jis(c),16,14)
                if rows is None and ch=='　': rows=[0]*16
                if rows is None: missing.append((kind,ch)); continue
                adv=17
            else:
                rows,a=ttf_glyph(klee,ch,26,22)
                left=min([x for r in rows for x in range(32) if r>>(31-x)&1] or [0])
                rows=[(r<<left)&0xffffffff for r in rows]
                adv=bw_of(rows)+3 if any(rows) else 12
                if ch in '：；、。，．！？':   # 約物は詰めすぎると半角に見えるので前後に余白
                    rows=[r>>3 for r in rows]
                    adv=bw_of(rows)+7
            gl.append((c,adv,max(bw_of(rows),1),rows))
        fonts.append((8 if kind==0 else 16 if kind==1 else 26,gl))
    if missing: print('字がない:',''.join(sorted(set(m[1] for m in missing))))
    # 書き出し
    out=bytearray(b'HXJP'+struct.pack('<I',1))
    ids=sorted(strs)
    hdr_len=20+4*len(fonts)
    body=bytearray()
    # 文字列の索引と本体
    idx_off=hdr_len
    idx=bytearray(); blob=bytearray()
    blob_off=idx_off+8*len(ids)
    for k in ids:
        idx+=struct.pack('<II',k,blob_off+len(blob)); blob+=strs[k]+b'\0'
    body=idx+blob
    while len(body)%4: body+=b'\0'
    font_offs=[]
    for h,gl in fonts:
        fo=hdr_len+len(body); font_offs.append(fo)
        tab=bytearray(struct.pack('<HH',h,len(gl)))
        bm_base=fo+4+8*len(gl)
        bms=bytearray()
        for c,adv,bw,rows in gl:
            tab+=struct.pack('<HBBI',c,adv,bw,bm_base+len(bms))
            bms+=struct.pack('<%dI'%h,*rows)
        body+=tab+bms
    out+=struct.pack('<II',len(ids),idx_off)+struct.pack('<I',len(fonts))+b''.join(struct.pack('<I',o) for o in font_offs)
    assert len(out)==hdr_len
    out+=body
    open('build/data.bin','wb').write(out)
    print('文字列',len(ids),'字',len(codes),'大きさ',len(out))
if __name__=='__main__': main()
