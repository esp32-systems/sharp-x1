# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      run.py
#       Purpose :   Check the memory, the picture, the timers, the sound, the disks, the keyboard and tapes.
#       Date :      26th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 run.py      The first part needs no ROMs : it makes an IPL that does the tests, and
#                           characters that are numbers from a formula. So GitHub can run it. The second
#                           part is only done if build/roms/sharp-x1 has the ROMs, and some of it if disks/basic.d88
#                           is HuBASIC (CZ-8FB01).
#
# *******************************************************************************************
# *******************************************************************************************

import os,shutil,struct,subprocess,sys,tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE,"../../..")
PROGRAM = os.path.join(ROOT,"build/x1")
ROMS = os.path.join(ROOT,"build/roms/sharp-x1")
BASIC = os.path.join(ROOT,"disks/basic.d88")
CODE = 0x8000                                                                   # Where the IPL copies itself, and what it finds
RESULTS = 0x9000
SECTOR = 0x9200
CLOCK = 4000000
wrong = 0

def Check(name,ok,why = ""):
    global wrong
    wrong += not ok
    print("{0:<44} {1} {2}".format(name,"ok" if ok else "WRONG","" if ok else why))

def Run(storage,model,frames,*options):
    dump,shot,sound = [ os.path.join(storage,n) for n in ("dump","shot","sound") ]
    subprocess.run([PROGRAM,"-storage",storage,"-headless","-speed","0","-model",model,"-frames",str(frames),"-dump",dump,"-screenshot",shot,"-samples",sound,*options],
                   check = True,stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    data = open(shot,"rb").read()
    return open(dump,"rb").read(),data[data.index(b"255\n") + 4:],open(sound,"rb").read()

def Shape(n): return ((n * 73) ^ (n >> 3) ^ (n >> 7)) & 0xFF

#
#       A few instructions of the Z80. One is 12 T-states if it is IN, and so on.
#
def LDA(n):         return [ 0x3E,n ]
def STORE(a):       return [ 0x32,a & 0xFF,a >> 8 ]
def LOAD(a):        return [ 0x3A,a & 0xFF,a >> 8 ]
def POKE(a,n):      return LDA(n) + STORE(a)
def KEEP(n):        return STORE(RESULTS + n)
def LDBC(n):        return [ 0x01,n & 0xFF,n >> 8 ]
def LDHL(n):        return [ 0x21,n & 0xFF,n >> 8 ]
def OUT(p,n):       return LDBC(p) + LDA(n) + [ 0xED,0x79 ]
def IN(p):          return LDBC(p) + [ 0xED,0x78 ]
def WAIT(p,bit,n):  return LDBC(p) + [ 0xED,0x78,0xE6,bit,0xFE,n,0x20,0xF8 ]    # Until those bits are that
def PAUSE():        return [ 0x06,0,0x10,0xFE ]                                 # LD B,0 ; DJNZ here

PALETTE = (0b10110010,0b11001100,0b01101010)
PRIORITY = 0b01000100
SHAPED = 0x80                                                                   # The turbo is given this character's shape

#
#       What this IPL does. Its interrupt count is at RESULTS + 16.
#
def IPL(model,sound):
    code = [ 0x31,0,0xF0 ]                                                      # LD SP,F000
    code += LDHL(0) + [ 0x36,0xA5,0x7E ] + KEEP(0) + OUT(0x1E00,0) + LOAD(0) + KEEP(1) + OUT(0x1D00,0) + LOAD(0) + KEEP(2)
    code += OUT(0x1A03,0x82) + OUT(0x1A02,0x40)                                 # 40 columns
    code += OUT(0x1000,PALETTE[0]) + OUT(0x1100,PALETTE[1]) + OUT(0x1200,PALETTE[2]) + OUT(0x1300,PRIORITY)
    code += LDBC(0x4000) + [ 0x79,0xA8,0x17,0x81,0xED,0x79,0x03,0x78,0xB1,0x20,0xF5 ] # Each byte of the graphics is from its address
    code += LDBC(0x2000) + [ 0x79,0xE6,0x0F,0xED,0x79,0xCB,0xE0,0x79,0xED,0x79,0xCB,0xA0,0x03,0x78,0xFE,0x28,0x20,0xEE ] # Attributes 0-F, and characters
    if model == "turbo":
        code += OUT(0x27FF,0x20) + OUT(0x37FF,SHAPED) + OUT(0x1FD0,0x20)
        for plane in range(3):
            for line in range(8): code += OUT(0x1500 + plane * 0x100 + line * 2,Shape(plane * 8 + line + 99))
        code += OUT(0x2000 + SHAPED,0x27) + OUT(0x1FD0,0)
    code += OUT(0xFFC,0x80) + PAUSE() + OUT(0xFF8,0x02) + PAUSE() + WAIT(0xFF8,1,0) # The disk : back to track 0
    code += OUT(0xFFA,2) + OUT(0xFF8,0x80) + PAUSE() + LDHL(SECTOR)             # Read sector 2
    code += LDBC(0xFF8) + [ 0xED,0x78,0xCB,0x4F,0x28,0x07,0x0E,0xFB,0xED,0xA2,0x04,0x0E,0xF8,0x0F,0x38,0xF0 ] # Data that is wanted, until it isn't busy
    code += IN(0xFF8) + KEEP(3)
    code += OUT(0xFFA,3) + OUT(0xFF8,0xA0) + LDHL(SECTOR)                       # and write it to sector 3
    code += LDBC(0xFF8) + PAUSE() + LDBC(0xFF8) + [ 0xED,0x78,0xCB,0x4F,0x28,0x07,0x0E,0xFB,0x04,0xED,0xA3,0x0E,0xF8,0x0F,0x38,0xF0 ]
    code += IN(0xFF8) + KEEP(4)
    if sound == "ay":
        code += [ i for r,d in ((7,0x3E),(0,125),(1,0),(8,15)) for i in OUT(0x1C00,r) + OUT(0x1B00,d) ]
    else:
        code += [ i for r,d in ((0x20,0xC7),(0x28,0x4A),(0x40,1),(0x60,0),(0x68,127),(0x70,127),(0x78,127),(0x80,31),(0xE0,15),(8,8)) for i in OUT(0x700,r) + OUT(0x701,d) + PAUSE() ]
    code += OUT(0x704,0x40) + OUT(0x704,0xA7) + OUT(0x704,250)                  # The FM board's CTC : every 256 * 250
    code += LDA(0xA0) + [ 0xED,0x47,0xED,0x5E ]                                 # Its interrupts are from A000
    code += LDHL(0xA100) + [ 0x22,0x40,0xA0,0xFB,0x18,0xFE ]                    # EI ; JR here
    rom = bytearray(0x1000 if model == "x1" else 0x8000)
    handler = [ 0xF5,0xE5,0x2A,0x10,0x90,0x23,0x22,0x10,0x90,0xE1,0xF1,0xFB,0xED,0x4D ]
    first = [ 0xF3 ] + LDHL(0x100) + [ 0x11,0,CODE >> 8 ] + LDBC(len(code)) + [ 0xED,0xB0 ] + LDHL(0x40) + [ 0x11,0,0xA1 ] + LDBC(len(handler)) + [ 0xED,0xB0,0xC3,0,CODE >> 8 ]
    rom[0:len(first)] = first
    rom[0x40:0x40 + len(handler)] = handler
    rom[0x100:0x100 + len(code)] = code
    return bytes(rom)

def Disk(sectors):
    track = b"".join(bytes([ 0,0,n + 1,1,len(sectors),0,0,0,0,0,0,0,0,0 ]) + struct.pack("<H",len(d)) + d for n,d in enumerate(sectors))
    return bytes(0x1C) + struct.pack("<I",0x2B0 + len(track)) + struct.pack("<I",0x2B0) + bytes(163 * 4) + track

def Hertz(sound,frames):
    left = struct.unpack("<{0}h".format(len(sound) // 2),sound)[::2][-48000 * 2:]
    middle = (max(left) + min(left)) / 2
    ups = [ i for i in range(1,len(left)) if left[i - 1] < middle <= left[i] ]
    return 48000 * (len(ups) - 1) / (ups[-1] - ups[0]) if len(ups) > 1 else 0

def Colour(text,graphics):
    n = text if text and not PRIORITY >> graphics & 1 else -1
    b,r,g = [ (n >> i & 1) if n >= 0 else PALETTE[i] >> graphics & 1 for i in range(3) ]
    return bytes([ 255 * r,255 * g,255 * b ])

def Graphic(port):
    a,b,c = port & 0xFF,port >> 8,port & 0xFF                                   # LD A,C ; XOR B ; RLA ; ADD A,C. (The carry was cleared by XOR.)
    return (((a ^ b) << 1) + c) & 0xFF

def NoROMs(work):
    os.makedirs(os.path.join(work,"systems/roms/sharp-x1"))
    font = bytes(Shape(n) for n in range(0x800))
    open(os.path.join(work,"systems/roms/sharp-x1/font8.x1"),"wb").write(font)
    open(os.path.join(work,"systems/roms/sharp-x1/font16.x1"),"wb").write(bytes(0x1000))
    disk = os.path.join(work,"t.d88")
    data = bytes(Shape(n * 7) for n in range(256))
    for model in ("x1","turbo"):
        for sound,pitch in ("ay",1000),("fm",440 * 4000000 / 3579545):
            open(disk,"wb").write(Disk([ bytes(256),data ] + [ bytes(256) ] * 14))
            open(os.path.join(work,"systems/roms/sharp-x1/ipl.x1" + ("t" if model == "turbo" else "")),"wb").write(IPL(model,sound))
            frames = 400
            dump,picture,samples = Run(work,model,frames,"-start","/t.d88")
            hertz = Hertz(samples,frames)
            Check("{0} : the {1}'s sound".format(model,"AY-3-8910" if sound == "ay" else "YM2151"),abs(hertz - pitch) < pitch * 0.004,"{0:.1f}Hz, not {1:.1f}".format(hertz,pitch))
        r = dump[RESULTS:RESULTS + 5]
        Check(model + " : its banks",r[:3] == bytes([ 0xF3,0xA5,0xF3 ]),r.hex())
        bad = 0
        for y in range(200):
            for x in range(320):
                at = (y >> 3) * 40 + (x >> 3)
                attribute,bit = at & 15,7 - (x & 7)
                if model == "turbo" and at & 0x7FF == SHAPED: planes = [ Shape(p * 8 + (y & 7) + 99) >> bit & 1 for p in range(3) ];attribute = 7
                else: planes = [ font[(at & 0xFF) * 8 + (y & 7)] >> bit & 1 ] * 3
                text = sum(((planes[p] & attribute >> p) ^ (attribute >> 3)) << p for p in range(3))
                graphics = sum((Graphic(0x4000 * (p + 1) + (y & 7) * 0x800 + at) >> bit & 1) << p for p in range(3))
                bad += picture[((60 + y * 3) * 1280 + x * 4) * 3:][:3] != Colour(text,graphics)
        Check(model + " : the picture",bad == 0,"{0} pixels".format(bad))
        count,want = dump[RESULTS + 16] | (dump[RESULTS + 17] << 8),frames / 62 * CLOCK / 256 / 250
        Check(model + " : interrupts",want * 0.8 < count < want,"{0}, not {1:.1f}".format(count,want)) # (The disk comes first.)
        Check(model + " : a disk is read",dump[SECTOR:SECTOR + 256] == data and r[3] == 0,"status {0:02X}".format(r[3]))
        after = open(disk,"rb").read()
        Check(model + " : and written",r[4] == 0 and after == Disk([ bytes(256),data,data ] + [ bytes(256) ] * 13),"status {0:02X}".format(r[4]))

#
#       With the real ROMs.
#
def Header(name,size,address): return (b"\x01" + name.ljust(13).encode() + b"Sys " + struct.pack("<HHH",size,address,address)).ljust(32,b"\0")

def Wave(blocks):                                                               # As the IPL's own routine reads it : 8000 samples a second
    out = []
    def Bits(bits):
        for b in bits: out.extend([ 1,1,0,0 ] if b else [ 1,0 ])
    for n,data in enumerate(blocks):
        mark = 40 if n == 0 else 20
        Bits([ 1 ] * 1000 + [ 0 ] * mark + [ 1 ] * mark + [ 1 ])
        ones = sum(bin(d).count("1") for d in data)
        for d in data + struct.pack(">H",ones): Bits([ 1 ] + [ d >> i & 1 for i in range(7,-1,-1) ])
        Bits([ 1 ])
    out += [ 0 ] * (-len(out) % 8)
    return b"TAPE" + bytes(0x18) + struct.pack("<III",8000,len(out),0) + bytes(sum(out[i + j] << (7 - j) for j in range(8)) for i in range(0,len(out),8))

def WithROMs(work):
    shutil.copytree(ROMS,os.path.join(work,"systems/roms/sharp-x1"))
    program = bytes([ 0xF3,0x18,0xFE ]) + bytes(Shape(n) for n in range(0x7FD))
    tape = os.path.join(work,"t.tap")
    for model in ("x1","turbo"):
        for how in ([],[ "-slow" ]):
            open(tape,"wb").write(Wave([ Header("TEST",len(program),0xA000),program ]))
            dump = Run(work,model,2500,"-start","/t.tap",*how)[0]
            Check("{0} : starts a tape{1}".format(model," slowly" if how else ""),dump[0xA000:0xA800] == program)
    if not os.path.exists(BASIC): return
    shutil.copy(BASIC,os.path.join(work,"b.d88"))
    text = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!\"#$%&'()=+*;:<>,.?/@-[]"
    dump = Run(work,"x1",3000,"-start","/b.d88","-type",text)[0]
    screen = dump[0x10000 + 0x1000:][:0x800]
    Check("BASIC : typing",text.encode() in screen)
    def Basic(model,frames,typed,*options):
        return b" ".join(Run(work,model,frames,"-disk0","/b.d88","-type","\\n\\n" + typed,*options)[0][0x11000:0x11400].split())
    program = "10 FOR I=1 TO 200:S=S+I:NEXT:PRINT S\\n"
    for how in ([],[ "-slow" ]):
        open(tape,"wb").close()
        Basic("x1",4500,program + 'SAVE "CAS:T"\\n',"-tape","/t.tap",*how)
        size = os.path.getsize(tape)
        shown = Basic("x1",4500,'LOAD "CAS:T"' + "\\n" * 90 + "RUN\\n","-tape","/t.tap",*how)
        Check("BASIC : a tape is written, and read" + (" slowly" if how else ""),b" 20100 " in shown,"{0} bytes : {1}".format(size,shown.decode("latin-1")[-150:]))
    Basic("x1",2000,program + 'SAVE "T"\\n')
    shown = Basic("x1",2000,'LOAD "T"' + "\\n" * 12 + "RUN\\n")
    Check("BASIC : the same with a disk",b" 20100 " in shown,shown.decode("latin-1")[-150:])

if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work: NoROMs(work)
    if os.path.exists(os.path.join(ROMS,"ipl.x1")):
        with tempfile.TemporaryDirectory() as work: WithROMs(work)
    print("{0} wrong".format(wrong))
    sys.exit(wrong != 0)
