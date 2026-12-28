# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      run.py
#       Purpose :   Check the chips, both machines' cartridge boards, what is plugged in, and files
#       Date :      28th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 run.py              It needs nothing else : its programs are here, and assembled by assembler.py.
#       python3 run.py <directory>  Then run every cartridge there too, and see that each draws something.
#
#       A 2600's test cartridge is made of 4K banks, all with the same program at $FC00, so that it runs whichever is there. Each 1K has its
#       number at offset $300. Answers are left in the RAM from $80, or are in the picture.
#
# *******************************************************************************************
# *******************************************************************************************

import glob,io,os,socket,struct,subprocess,sys,tempfile,time,zipfile
from assembler import Assemble

HERE = os.path.dirname(os.path.abspath(__file__))
PROGRAM = os.path.join(HERE,"../../../build/atari7800")
sys.path.insert(0,os.path.join(HERE,"../../scripts"))
COLOUR = 3579545                                                                            # Colour clocks a second
wrong = 0

def Check(name,ok,why = ""):
    global wrong
    wrong += not ok
    print("{0:<64} {1} {2}".format(name,"ok" if ok else "WRONG","" if ok else why))

class Result: pass

def Run(work,cartridge,frames,*options,name = "t.a26"):
    paths = [ os.path.join(work,n) for n in ("dump","shot","sound") ]
    if cartridge is not None:
        with open(os.path.join(work,name),"wb") as f: f.write(cartridge)
    p = subprocess.run([ PROGRAM,"-storage",work,"-headless","-speed","0","-frames",str(frames),"-start","/" + name,"-norom","-report","-dump",paths[0],
                         "-screenshot",paths[1],"-samples",paths[2],*options ],check = True,stdout = subprocess.PIPE,stderr = subprocess.DEVNULL)
    r = Result()
    r.memory,shot,r.sound = [ open(n,"rb").read() for n in paths ]
    r.shot = shot[shot.index(b"255\n") + 4:]
    r.report = [ l for l in p.stdout.decode("latin-1").split("\n") if l.startswith("report") ][0]
    return r

def Pixel(r,x,y): return r.shot[((y * 3 + 1) * 1280 + 160 + x * 3 + 1) * 3:][:3]            # Of 320 x 240, with the sharp shape
def Lines(r): return int(r.report.split("lines ")[1].split(" ")[0])
def Board(r): return r.report.split("board ")[1].split(" :")[0]

# *******************************************************************************************
#
#                                         The 2600
#
# *******************************************************************************************

START = "start: sei : cld : ldx #$ff : txs : lda #0\nclear: sta $00,x : dex : bne clear\n"
def Cartridge(source,banks = 1,text = b"",isRAM = False):
    code = Assemble(START + source + "\nstop: jmp stop\n .org $fffa\n .word start,start,start",0xFC00)
    if any(code[0x300 - 0:0x301]) and code[0x300] != 0xFF: raise ValueError("The program is too long")
    rom = bytearray()
    for n in range(banks * 4):
        k = bytearray(b"\xff" * 0x400) if n % 4 != 3 else bytearray(code)
        k[0x300] = n
        if n % 4 == 0 and not isRAM: k[0x10] = n + 1                                        # (Where it is all the same, it is RAM)
        rom += k
    rom[0x200:0x200 + len(text)] = text
    return bytes(rom)

def Kernel(setup,line,top = 37,middle = 192,bottom = 30):
    """A picture : setup once, then line for each of its lines, after a WSYNC. X has the line, going down."""
    return setup + """
frame: lda #2 : sta $00 : sta $02 : sta $02 : sta $02 : lda #0 : sta $00 : lda #2 : sta $01
ldx #{0}\ntop: sta $02 : dex : bne top : stx $01
ldx #{1}\nmiddle: sta $02 : {3}\ndex : bne middle
sta $02 : lda #2 : sta $01 : ldx #{2}\nbottom: sta $02 : dex : bne bottom : jmp frame""".format(top - 1,middle,bottom,line)

LINE = 60                                                                                   # Any row that has the picture in it

def Row(r,y = LINE):
    """Each of the 160 pixels of a row"""
    return [ Pixel(r,x * 2,y) for x in range(160) ]
def Lit(r,y = LINE,back = None):
    row = Row(r,y)
    back = back or max(set(row),key = row.count)
    return [ x for x in range(160) if row[x] != back ]

def Processor(work):
    tests = (                                                                               # What it does, then A and the flags
        ("adc, decimal","sed : sec : lda #$19 : adc #$28 : cld",0x48,0x04),
        ("adc, decimal, a carry","sed : clc : lda #$75 : adc #$50 : cld",0x25,0xC5),
        ("sbc, decimal","sed : sec : lda #$42 : sbc #$13 : cld",0x29,0x05),
        ("adc, binary","clc : lda #$7f : adc #1",0x80,0xC4),
        ("(zp),y, over a page","lda #$ff : sta $f0 : lda #$fb : sta $f1 : ldx #4 : stx $f2 : sty $f3 : ldy #1 : lda ($f0),y : ldy $f3",0x78,0x04),
        ("lax, not official","lda #$81 : sta $f0 : lda #0 : .byte $a7,$f0 : txa",0x81,0x84),
        ("the stack is the RAM","lda #$5a : pha : lda $ff",0x5A,0x04))
    code = "ldy #0\n" + "\n".join("ldx #$ff : txs : clv : clc : " + t[1] + " : php : sta $80,y : pla : and #$cf : sta $81,y : iny : iny" for t in tests)
    r = Run(work,Cartridge(code),10)
    for i,(name,_,a,p) in enumerate(tests):
        got = r.memory[0x80 + i * 2:][:2]
        Check("Processor : " + name,got == bytes([ a,p ]),got.hex() + ", not " + bytes([ a,p ]).hex())

def Timer(work):
    #       INTIM goes down a cycle after it is set, and then every 64. Below 0 it goes down every cycle.
    code = "lda #5 : sta $296 : lda $284 : sta $80\nldx #10\nw: dex : bne w : nop : nop : lda $284 : sta $81\n" + \
           "wait: lda $284 : bne wait\nldx #13\nw2: dex : bne w2 : lda $284 : sta $82 : lda $285 : sta $83 : lda $285 : sta $84"
    m = Run(work,Cartridge(code),10).memory
    Check("Timer : it goes down at once",m[0x80] == 4,str(m[0x80]))
    Check("Timer : then once in 64 cycles",m[0x81] == 3 or m[0x81] == 4,str(m[0x81]))
    Check("Timer : below 0, once a cycle",m[0x82] > 0xE0,hex(m[0x82]))
    for name,lines,region in (("262, NTSC",37 + 192 + 30 + 3,"NTSC"),("312, PAL",45 + 228 + 36 + 3,"PAL")):
        r = Run(work,Cartridge(Kernel("","nop",*((37,192,30) if region == "NTSC" else (45,228,36)))),70)
        Check("Frame : {0} lines, and it is known from them".format(name),Lines(r) == lines and "2600, " + region + " " in r.report,r.report)

def Picture(work):
    setup = "lda #$1e : sta $06 : lda #$c8 : sta $07 : lda #$46 : sta $08 : lda #0 : sta $09 : sta $1b : sta $1c\n"
    show = setup + "lda #$ff : sta $1b\n"
    #       RESP0's last cycle, then the player is 5 pixels on, or at 3 if it is in the blank
    for nops in (4,8,15,20):
        line = " : ".join([ "nop" ] * nops) + " : sta $10"
        r = Run(work,Cartridge(Kernel(show,line)),10)
        end = (nops * 2 + 3) * 3
        want = end - 68 + 5 if end >= 68 else 3
        got = Lit(r)
        Check("TIA : RESP0 in cycle {0}".format(nops * 2 + 3),got == list(range(want,want + 8)),"{0}, not {1}".format(got[:1],want))
    line = " : ".join([ "nop" ] * 15) + " : sta {0}"
    r = Run(work,Cartridge(Kernel(setup + "lda #2 : sta $1d : lda #$20 : sta $04",line.format("$12"))),10)
    Check("TIA : a missile is a pixel to the left of a player, and 4 wide",Lit(r) == list(range(35,39)),str(Lit(r)))
    r = Run(work,Cartridge(Kernel(setup + "lda #2 : sta $1f",line.format("$14"))),10)
    Check("TIA : the ball",Lit(r) == [ 35 ],str(Lit(r)))
    many = "ldx #2 : stx $1f : " + " : ".join([ "nop" ] * 13) + " : sta $14 : nop : nop : sta $14 : nop : nop : nop : sta $14 : ldx #0 : stx $1f"
    r = Run(work,Cartridge(Kernel(setup + "lda #0",many)),10)
    Check("TIA : the ball is drawn at once, each time",len(Lit(r)) == 3 and Lit(r)[1] - Lit(r)[0] == 21 and Lit(r)[2] - Lit(r)[1] == 27,str(Lit(r)))
    place = "sta $02 : " + line.format("$10") + "\n"                                        # Once : at 36
    for size,copies,width in ((1,(0,16),8),(2,(0,32),8),(3,(0,16,32),8),(4,(0,64),8),(6,(0,32,64),8),(5,(1,),16),(7,(1,),32)):
        r = Run(work,Cartridge(Kernel(show + place + "lda #{0} : sta $04".format(size),"nop")),10)
        want = [ 36 + c + i for c in copies for i in range(width) ]
        Check("TIA : NUSIZ {0}".format(size),Lit(r) == want,str(Lit(r)))
    r = Run(work,Cartridge(Kernel(show.replace("$ff","$b0") + place + "lda #8 : sta $0b","nop")),10)
    Check("TIA : a player the other way round",Lit(r) == [ 40,41,43 ],str(Lit(r)))
    for motion,by in ((0x70,-7),(0x10,-1),(0x80,8),(0xF0,1)):
        r = Run(work,Cartridge(Kernel(show + place + "lda #{0} : sta $20 : sta $02 : sta $2a".format(motion),"nop")),10)
        Check("TIA : HMOVE by {0}".format(by),Lit(r)[:1] == [ 36 + by ],str(Lit(r)[:1]))
    r = Run(work,Cartridge(Kernel(setup + "lda #$36 : sta $09","sta $2a")),10)
    row = Row(r)
    Check("TIA : HMOVE's comb",row[:8] == [ b"\0\0\0" ] * 8 and row[8] != b"\0\0\0",str(row[:9]))

    field = setup + "lda #$50 : sta $0d : lda #$c1 : sta $0e : lda #$0f : sta $0f\n"
    bits = [ 1,0,1,0,1,1,0,0,0,0,0,1,1,1,1,1,0,0,0,0 ]                                      # As it is seen : PF0 from bit 4, PF1 from 7, PF2 from 0
    for name,control,right in (("the playfield, repeated",0,bits),("the playfield, reflected",1,bits[::-1])):
        r = Run(work,Cartridge(Kernel(field + "lda #{0} : sta $0a".format(control),"nop")),10)
        Check("TIA : " + name,Lit(r,back = b"\0\0\0") == [ x for x in range(160) if (bits + right)[x // 4] ],str(Lit(r)))
    r = Run(work,Cartridge(Kernel(field + "lda #2 : sta $0a","nop")),10)
    a,b = Pixel(r,2,LINE),Pixel(r,164,LINE)
    Check("TIA : its score colours",a != b and a[0] > 200 and b[1] > b[0],a.hex() + " " + b.hex())
    for control,isBehind in ((0,False),(4,True)):
        r = Run(work,Cartridge(Kernel(show + place + "lda #$ff : sta $0d : sta $0e : sta $0f : lda #{0} : sta $0a".format(control),"nop")),10)
        Check("TIA : a player is {0} the playfield".format("behind" if isBehind else "in front of"),(Pixel(r,80,LINE) == Pixel(r,0,LINE)) == isBehind)
    late = show.replace("sta $1b","lda #$ff : sta $1b",1) + place + "lda #1 : sta $25 : lda #0 : sta $1b : sta $1c : lda #$ff : sta $1b"
    seen = [ Lit(Run(work,Cartridge(Kernel(late + more,"nop")),10)) for more in (""," : lda #0 : sta $1c") ]
    Check("TIA : VDELP0 shows what was there when GRP1 was last written",seen == [ [],list(range(36,44)) ],str(seen))
    hits = "\nldx #7\nhits: lda $00,x : and #$c0 : sta $80,x : dex : bpl hits : ldx #0 : jmp stop"
    both = "sta $02 : " + " : ".join([ "nop" ] * 15) + " : sta $10 : lda #$ff : sta $1c : sta $1b : lda #2 : sta $1d : sta $02 : " + " : ".join([ "nop" ] * 15) + " : sta $11 : sta $02 : sta $02 : sta $02"
    m = Run(work,Cartridge(setup + both + hits),10).memory[0x80:0x88]
    Check("TIA : collisions, player and player",m[7] == 0x80 and m[2] == 0,m.hex())
    m = Run(work,Cartridge(setup + both + " : sta $2c : lda #0 : sta $1b : sta $1c : sta $2c" + hits),10).memory[0x80:0x88]
    Check("TIA : and they are cleared",m[7] == 0,m.hex())

def Hertz(sound,skip = 0.3):
    left = struct.unpack("<{0}h".format(len(sound) // 2),sound)[::2][int(skip * 48000):]
    middle = (max(left) + min(left)) / 2
    ups = [ i for i in range(1,len(left)) if left[i - 1] < middle <= left[i] ]
    return 48000 * (len(ups) - 1) / (ups[-1] - ups[0]) if len(ups) > 1 else 0

def Repeats(sound,length):
    """How alike it is after so many samples, 0 to 1. What it repeats after isn't a whole number, so in between is worked out"""
    left = struct.unpack("<{0}h".format(len(sound) // 2),sound)[::2][14400:43200]
    whole,part = int(length),length - int(length)
    a = left[:20000];b = [ left[i + whole] * (1 - part) + left[i + whole + 1] * part for i in range(20000) ]
    return 1 - sum(abs(x - y) for x,y in zip(a,b)) / max(1,sum(abs(x - sum(left) / len(left)) for x in a))

def Loud(sound):
    left = struct.unpack("<{0}h".format(len(sound) // 2),sound)[::2][24000:48000]
    return max(left) - min(left)

def Sound(work):
    def Play(control,pitch,volume = 15,voice = 0): return Run(work,Cartridge(Kernel("lda #{0} : sta ${3:x} : lda #{1} : sta ${4:x} : lda #{2} : sta ${5:x}".format(control,pitch,volume,0x15 + voice,0x17 + voice,0x19 + voice),"nop")),90).sound
    step = COLOUR / 114
    for control,pitch,divide in ((4,31,2),(4,7,2),(12,31,6),(12,15,6)):
        want = step / divide / (pitch + 1)
        got = Hertz(Play(control,pitch))
        Check("Sound : AUDC {0}, AUDF {1}, {2:.1f} Hz".format(control,pitch,want),abs(got - want) < want * 0.005,"{0:.1f}".format(got))
    for control,pitch,length in ((1,7,15),(7,3,31),(3,1,465),(6,2,31)):
        samples = 48000 * length * (pitch + 1) / step
        got,other = Repeats(Play(control,pitch),samples),Repeats(Play(control,pitch),samples * 0.77)
        Check("Sound : AUDC {0} repeats after {1} steps".format(control,length),got > 0.8 and got > other + 0.3,"{0:.2f}, {1:.2f}".format(got,other))
    Check("Sound : the second voice",abs(Hertz(Play(4,15,15,1)) - step / 32) < 5)
    loud,quiet = Loud(Play(4,31)),Loud(Play(4,31,5))
    Check("Sound : volume",loud > quiet * 1.8 > 200,"{0}, {1}".format(loud,quiet))
    Check("Sound : AUDC 0 is only a level",Loud(Play(0,31)) < loud / 20)

BOARDS = (          # What it is, 4Ks, what is in it that says so, what is done, and the 1Ks that are then at $F000 $F400 $F800 $FC00 (None : not looked at)
    ("4K",1,b"","",(0,1,2,3)),
    ("F8",2,b"","lda $fff8",(0,1,2,3)),
    ("F8",2,b"","lda $fff8 : sta $fff9",(4,5,6,7)),
    ("F6",4,b"","lda $fff8",(8,9,10,11)),
    ("F4",8,b"","lda $fff9",(20,21,22,23)),
    ("FA",3,b"","lda #$77 : sta $f012 : lda $fff9 : lda $f112 : sta $90",(4,5,6,7)),
    ("EF",16,b"\xad\xe0\xff","lda $ffe9",(36,37,38,39)),
    ("DF",32,b"DFDF","lda $ffd1",(68,69,70,71)),
    ("BF",64,b"BFBF","lda $ff91",(68,69,70,71)),
    ("F0",16,b"","lda $fff0",(0,1,2,3)),
    ("E0",2,b"\xad\xe0\x1f","lda $ffe2 : lda $ffeb : lda $fff5",(2,3,5,7)),
    ("E7",4,b"\xad\xe5\xff","lda $ffe3 : lda #$77 : ldx $ffe9 : sta $f812 : lda $ffe8 : lda $ffe9 : lda $f912 : sta $90",(6,7,None,15)),
    ("3F",2,b"\x85\x3f\x85\x3f","lda #2 : sta $3f",(4,5,6,7)),
    ("3E",8,b"\x85\x3e\xa9\x00\x85\x3f\x85\x3f","lda #3 : sta $3e : lda #$77 : sta $f412 : lda #5 : sta $3f : lda #3 : sta $3e : lda $f012 : sta $90 : lda #5 : sta $3f",(10,11,30,31)),
    ("UA",2,b"\x8d\x40\x02","sta $240",(4,5,6,7)),
    ("0840",2,b"\xad\x00\x08\xad\x40\x08","lda $840",(4,5,6,7)),
    ("SB",32,b"\xbd\x00\x08","lda $805",(20,21,22,23)),
    ("X07",16,b"\xad\x0d\x08","lda $85d",(20,21,22,23)),
)
def Boards(work):
    for name,banks,text,code,want in BOARDS:
        r = Run(work,Cartridge(code + "\n" + "\n".join("lda ${0:x} : sta ${1:x}".format(0xF300 + i * 0x400,0x80 + i) for i in range(4)),banks,text),10,"-region","ntsc")
        got = tuple(r.memory[0x80:0x84])
        Check("Board {0}{1}".format(name,", " + code.split(" : ")[0] if code else ""),Board(r) == name and all(w is None or w == g for w,g in zip(want,got)) and ("$90" not in code or r.memory[0x90] == 0x77),
              "{0}, {1} {2:x}".format(Board(r),got,r.memory[0x90]))
    for name,banks in (("F8SC",2),("F6SC",4),("F4SC",8)):
        rom = bytearray(Cartridge("lda #$66 : sta $f012 : lda $fff9 : lda $f092 : sta $90",banks,isRAM = True))
        r = Run(work,bytes(rom),10,"-region","ntsc")
        Check("Board " + name,Board(r) == name and r.memory[0x90] == 0x66,Board(r) + r.memory[0x90:0x91].hex())

STICKS = ("-left","joystick","-right","joystick","-region","ntsc")
READ = "loop: sta $02 : lda $280 : sta $80 : lda $282 : sta $81 : ldx #5\nin: lda $08,x : and #$80 : sta $82,x : dex : bpl in : jmp loop"
def Plugged(work):
    for name,letter,at,want in (("right","r",0x80,0x7F),("left","l",0x80,0xBF),("down","d",0x80,0xDF),("up","u",0x80,0xEF),("fire","a",0x86,0),("select","t",0x81,0x3D),("reset","s",0x81,0x3E)):
        r = Run(work,Cartridge(READ),20,"-press","5:" + letter,*STICKS)
        Check("Joystick : " + name,r.memory[at] == want,r.memory[0x80:0x88].hex())
    r = Run(work,Cartridge(READ),20,"-press","5:r/la",*STICKS)
    Check("Joystick : and the right one",r.memory[0x80] == 0x7B and r.memory[0x86:0x88] == b"\x80\0",r.memory[0x80:0x88].hex())
    r = Run(work,Cartridge(READ),20,"-switches","7","-region","ntsc")
    Check("Switches : black and white, and both difficulties",r.memory[0x81] == 0xF7,hex(r.memory[0x81]))
    paddle = "loop: lda #$82 : sta $01 : sta $02 : sta $02 : lda #2 : sta $01 : ldx #0\ncharge: sta $02 : lda $08 : bmi done : inx : bne charge\ndone: stx $80 : lda $280 : sta $81 : jmp loop"
    turns = [ Run(work,Cartridge(paddle),30,"-press","5:" + k,"-left","paddles","-region","ntsc").memory[0x80] for k in "<=>" ]
    Check("Paddles : where one is turned to",(turns[0] == 0 or turns[0] > 240) and 100 < turns[1] < 200 and turns[2] < 12,str(turns))
    r = Run(work,Cartridge(paddle),30,"-press","5:a/a","-left","paddles","-region","ntsc")
    Check("Paddles : their buttons",r.memory[0x81] == 0x3F,hex(r.memory[0x81]))
    keys = "lda #$ff : sta $281 : lda #0 : sta $01\nloop: ldy #3 : lda #$77\nrow: sta $280 : pha : sta $02 : sta $02 : sta $02 : sta $02 : sta $02 : sta $02\nlda $08 : asl : lda #0 : rol : asl : sta $90 : lda $09 : asl : lda $90 : adc #0 : asl : sta $90 : lda $0c : asl : lda $90 : adc #0 : sta $80,y\npla : sec : ror : dey : bpl row : jmp loop"
    for key,row,want in (("1",0,3),("5",1,5),("9",2,6),("*",3,3),("0",3,5),("#",3,6)):
        r = Run(work,Cartridge(keys),30,"-press","5:" + key,"-left","keypad","-region","ntsc")
        Check("Keypad : " + key,r.memory[0x80:0x84] == bytes(want if i == row else 7 for i in range(4)),r.memory[0x80:0x84].hex())

# *******************************************************************************************
#
#                                         The 7800
#
# *******************************************************************************************

START7 = """start: sei : cld : lda #7 : sta $01 : lda #$7f : sta $3c : ldx #$ff : txs : lda #0 : sta $38 : sta $20
ldx #0\ncopy: lda lists,x : sta $1800,x : inx : bne copy
wait1: bit $28 : bmi wait1\nwait2: bit $28 : bpl wait2
"""
SHOW7 = "lda #$18 : sta $2c : lda #0 : sta $30 : lda #$1e : sta $21 : lda #$46 : sta $22 : lda #$96 : sta $23 : lda #$c8 : sta $25 : lda #{0} : sta $3c\n"
def Header(size,board = 0,region = 0,ports = (1,1)):
    return b"\1ATARI7800" + bytes(7) + b"test".ljust(32,b"\0") + struct.pack(">IHBBB",size,board,ports[0],ports[1],region) + bytes(42) + b"ACTUAL CART DATA STARTS HERE"
def Cartridge7(source,lists,banks = 1,board = 0,nmi = "none",ports = (1,1),region = 0,isTurned = False):
    """16K banks, all with the same program at $F000, and its number at the start. Patterns are at $E000, a page for each line : $ff there"""
    code = Assemble(START7 + source + "\nstop: jmp stop\nnone: rti\nlists: .byte " + ",".join(str(b) for b in lists.ljust(256,b"\0")) + "\n .org $fffa\n .word " + nmi + ",start,none",0xF000)
    body = bytearray(0x3000);body[0x2000:0x3000] = b"\x1b" * 0x1000
    rom = b"".join(bytes([ n ]) + bytes(body[1:]) + code for n in range(banks))
    if isTurned: rom = rom[:-0x4000] + rom[-0x2000:] + rom[-0x4000:-0x2000]                 # The last bank's halves the other way round
    return Header(len(rom),board,region,ports).ljust(128,b"\0")[:128] + rom

def Lists(*zones):
    """A list of lists at $1800, for zones of (height, flags, objects). Then nothing"""
    dll,dl = bytearray(),bytearray()
    for height,flags,objects in zones + ((16,0,b""),) * 12:
        at = 0x1860 + len(dl)
        dll += bytes([ flags | (height - 1),at >> 8,at & 0xFF ])
        dl += objects + (b"\0\0" if objects or not dl else b"\0\0")
    return bytes(dll).ljust(0x60,b"\0") + bytes(dl)
def Direct(page,x,width = 2,palette = 0): return bytes([ 0,palette << 5 | (32 - width) & 31,page,x ])
TOP7 = 3                                                                                    # MARIA's line 0 isn't shown : it is this row less one zone

def Maria(work):
    space = (16,0,b"")
    r = Run(work,Cartridge7(SHOW7.format(0x40),Lists(space,(16,0,Direct(0xE0,20)))),20,name = "t.a78")
    Check("7800 : it is one, of 263 lines","7800, NTSC" in r.report and Lines(r) == 263,r.report)
    rows = [ y for y in range(240) if Pixel(r,44,y) != b"\0\0\0" ]
    Check("MARIA : a zone of 16 lines",len(rows) == 16,str(rows))
    y = rows[4] if rows else 10
    seen = [ Pixel(r,x,y) for x in range(36,60) ]
    a,b,c = seen[6],seen[8],seen[10]
    Check("MARIA : 160A, its three colours and what shows through",seen[4:6] == [ b"\0\0\0" ] * 2 and a != b != c and a == seen[7] and seen[12] == b"\0\0\0" and seen[14] == a and seen[20] == b"\0\0\0" and seen[0] == b"\0\0\0",
          " ".join(s.hex() for s in seen))
    r = Run(work,Cartridge7(SHOW7.format(0x43),Lists(space,(16,0,Direct(0xE0,20)))),20,name = "t.a78")
    seen = "".join("0" if Pixel(r,x,y) == b"\0\0\0" else "1" for x in range(38,58))
    Check("MARIA : 320A, a bit for each pixel",seen == "00" + "00011011" * 2 + "00",seen)
    r = Run(work,Cartridge7(SHOW7.format(0x40),Lists(space,(16,0,Direct(0xE0,20) + Direct(0xE0,22,1,1)))),20,name = "t.a78")
    seen = [ Pixel(r,x,y) for x in (42,44,46,48) ]
    Check("MARIA : the last object is in front",seen[0] == a and seen[1] == b and seen[2] not in (a,b,c),str(seen))
    holes = Lists(space,(16,0,Direct(0xE0,20)),(16,0x40,Direct(0x90,20)),(16,0x40,Direct(0xE0,60)))
    r = Run(work,Cartridge7(SHOW7.format(0x40),holes,3),20,name = "t.a78")
    Check("MARIA : nothing is in a hole",Pixel(r,44,y + 16) == b"\0\0\0" and Pixel(r,124,y + 32) != b"\0\0\0",Pixel(r,44,y + 16).hex())
    nmi = "jmp main\nnmi: pha : inc $80 : lda #$36 : sta $20 : sta $24 : sta $24 : lda #0 : sta $20 : pla : rti\nmain: "
    r = Run(work,Cartridge7(nmi + SHOW7.format(0x40),Lists(space,(16,0x80,b""),space),nmi = "nmi"),60,name = "t.a78")
    rows = [ y for y in range(240) if Pixel(r,300,y) != b"\0\0\0" ]
    Check("MARIA : an interrupt before a zone, once a frame",0 < len(rows) < 4 and 50 < r.memory[0x80] < 62,"{0} {1}".format(rows,r.memory[0x80]))
    #       How much of the processor's time it takes. A loop of 8 cycles in the picture, with nothing, and with a lot, to draw.
    count = "loop: bit $28 : bmi loop\nl2: bit $28 : bpl l2 : bmi go\ngo: lda #0 : sta $80 : sta $81\nl3: bit $28 : bmi l3\nl4: inc $80 : bne l5 : inc $81\nl5: bit $28 : bpl l4 : lda $80 : sta $82 : lda $81 : sta $83 : jmp loop"
    counts = []
    for objects in (b"",Direct(0xE0,0,31)):
        m = Run(work,Cartridge7(SHOW7.format(0x40) + count,Lists(*[ (16,0,objects) ] * 15)),20,name = "t.a78").memory
        counts.append(m[0x82] | m[0x83] << 8)
    lost = (counts[0] - counts[1]) * 14 * 4 / 240                                           # 14 cycles of 4 of its clocks, in 240 lines
    Check("MARIA : the time that an object of 31 bytes takes",abs(lost - (8 + 31 * 3)) < 8,"{0:.0f}, not {1}".format(lost,8 + 31 * 3))

def Boards7(work):
    see = "\nlda $4000 : sta $80 : lda $8000 : sta $81 : lda $c000 : sta $82"
    for name,banks,board,code,want in (("linear, 48K",3,0,"",(0,1,2)),("SuperGame",8,2,"lda #3 : sta $8000",(6,3,7)),("SuperGame, ROM at $4000",9,0x0A,"lda #3 : sta $8000",(0,4,8)),
                                       ("SuperGame, RAM at $4000",8,6,"lda #5 : sta $8000 : lda #$77 : sta $4000",(0x77,5,7)),("Absolute",4,0x200,"lda #2 : sta $8000",(1,2,3))):
        r = Run(work,Cartridge7(code + see,b"",banks,board),10,name = "t.a78")
        Check("Board 7800 : " + name,tuple(r.memory[0x80:0x83]) == want,r.memory[0x80:0x83].hex())
    r = Run(work,Cartridge7("lda #3 : sta $ff83 : lda $a000 : sta $80",b"",8,0x100,isTurned = True),10,name = "t.a78")
    Check("Board 7800 : Activision",r.memory[0x80] == 3,hex(r.memory[0x80]))
    #       Headers that are wrong, which it puts right
    turned = Cartridge7("lda #3 : sta $ff83 : lda $a000 : sta $80",b"",8,2,isTurned = True)
    r = Run(work,turned,10,name = "t.a78")
    Check("Header : Activision's, that says SuperGame",r.memory[0x80] == 3 and "board Activision" in r.report,r.report)
    nine = Cartridge7("lda #3 : sta $8000" + see,b"",9,0x0A)
    r = Run(work,nine[:128] + nine[128 + 0x4000:] + nine[128:128 + 0x3ff0] + bytes(16),10,name = "t.a78")
    Check("Header : its first bank last",tuple(r.memory[0x80:0x83]) == (0,4,8),r.memory[0x80:0x83].hex())
    two = Cartridge7("lda #$5a : sta $80",b"",2)
    for name,data in (("two of them",two[:128] + two),("two, one empty",two[:128] + bytes(128) + two[128:]),("none in it",bytes(128) + two[128:-8] + b"\xff\x83" + two[-6:]),("128 bytes too many",two + b"\xff" * 128),
                      ("16K of nothing at the end",two + bytes(0x4000)),("18 bytes gone at the start",two[:128] + two[128 + 18:])):
        r = Run(work,data,10,name = "t.a78")
        Check("Header : " + name,r.memory[0x80] == 0x5A and "7800" in r.report,r.report)
    r = Run(work,Cartridge7("lda $2800 : sta $80 : lda #$77 : sta $2000 : lda $2800 : sta $81",b""),10,name = "t.a78")
    Check("7800 : its RAM isn't at $2800 too",r.memory[0x81] != 0x77,r.memory[0x80:0x82].hex())
    pokey = "lda #3 : sta $400f : lda #0 : sta $4008 : lda #{0} : sta $4000 : lda #$af : sta $4001 : lda $400a : sta $80 : nop : lda $400a : sta $81"
    r = Run(work,Cartridge7(pokey.format(100),b"",2,1),90,name = "t.a78")
    want = COLOUR / 2 / 28 / 2 / 101
    Check("Sound : a POKEY, {0:.0f} Hz".format(want),abs(Hertz(r.sound) - want) < want * 0.01,"{0:.1f}".format(Hertz(r.sound)))
    Check("POKEY : its random number",r.memory[0x80] != r.memory[0x81],r.memory[0x80:0x82].hex())
    r = Run(work,Cartridge7("lda #15 : sta $19 : lda #4 : sta $15 : lda #31 : sta $17",b""),90,name = "t.a78")
    Check("Sound : a 7800's TIA is no faster",abs(Hertz(r.sound) - COLOUR / 114 / 64) < 3,"{0:.1f}".format(Hertz(r.sound)))

def Plugged7(work):
    loop = "lda #$14 : sta $283 : lda #0 : sta $282\n" + READ
    r = Run(work,Cartridge7(loop,b""),20,"-press","5:a",name = "t.a78")
    Check("7800's joystick : the left button",r.memory[0x82:0x84] == b"\0\x80",r.memory[0x80:0x88].hex())
    r = Run(work,Cartridge7(loop,b""),20,"-press","5:b",name = "t.a78")
    Check("7800's joystick : the right one",r.memory[0x82:0x84] == b"\x80\0",r.memory[0x80:0x88].hex())
    r = Run(work,Cartridge7(READ,b""),20,"-press","5:b",name = "t.a78")
    Check("7800's joystick : either, as a 2600's",r.memory[0x86] == 0,r.memory[0x80:0x88].hex())

# *******************************************************************************************
#
#                                    Files, and control.py
#
# *******************************************************************************************

def Files(work):
    whole = Cartridge("lda $fff8 : lda $f300 : sta $80",4)
    data = io.BytesIO()
    with zipfile.ZipFile(data,"w",zipfile.ZIP_DEFLATED) as z: z.writestr("readme.txt","x");z.writestr("game.a26",whole)
    Check("Files : one in a .zip",Run(work,data.getvalue(),10,name = "t.zip").memory[0x80] == 8)
    r = Run(work,Cartridge(Kernel("","nop")),70,name = "Something (PAL).a26")
    Check("Files : the name says that it is PAL","2600, PAL" in r.report,r.report)
    r = Run(work,Cartridge(Kernel("","nop")),70,name = "Kaboom! (1981).a26")
    Check("Files : and what is plugged in","ports Paddles" in r.report,r.report)
    r = Run(work,Cartridge7("",b"",region = 1),20,name = "t.a78")
    Check("Files : a 7800's header says PAL","7800, PAL" in r.report and Lines(r) == 313,r.report)
    r = Run(work,Cartridge7("",b""),20,name = "t (PAL).a78")
    Check("Files : or its name does","7800, PAL" in r.report,r.report)
    game = Cartridge7("",b"")
    for name,bad in (("an empty file",b""),("rubbish",b"\x55" * 5000),("half a header",game[:60]),("only a header",game[:128]),("a board that isn't one",game[:53] + b"\xff\xff" + game[55:]),
                     ("half of its ROM",game[:9000]),("a .zip that is cut off",data.getvalue()[:300]),("one byte",b"\0"),("one that is too long",whole + b"\0" * 77),("3MB",bytes(3 << 20))):
        for ext in ("a26","a78"):
            try: Run(work,bad,5,name = "bad.zip" if "zip" in name else "bad." + ext);ok = True
            except subprocess.CalledProcessError as e: ok = e.returncode >= 0
            except IndexError: ok = True
            Check("Files : it survives {0} ({1})".format(name,ext),ok)

def Control(work):
    import control
    with open(os.path.join(work,"p.a26"),"wb") as f: f.write(Cartridge(READ))
    with open(os.path.join(work,"g.a26"),"wb") as f: f.write(Cartridge(Kernel("lda #$0e : sta $09"," : ".join([ "nop" ] * 22) + " : lda $0c : bmi dark : inc $80\ndark: nop") ))
    with socket.socket() as s: s.bind(("127.0.0.1",0));port = str(s.getsockname()[1])
    p = subprocess.Popen([ PROGRAM,"-storage",work,"-headless","-control",port,*STICKS ],stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    try:
        time.sleep(1.0)
        link = control.Link("tcp:127.0.0.1:" + port)
        link.Command("CART","/p.a26".encode().hex());link.Command("RESUME");time.sleep(0.3)
        for keys,at,want in (("52",0x80,0xEF),("4F",0x80,0x7F),("1B",0x86,0),("28",0x81,0x3E),("2B",0x81,0x3D),("",0x80,0xFF)): # Up, right, X, return, tab, none
            link.Command("KEYS","0",*([ keys ] if keys else []));time.sleep(0.15)
            seen = control.ReadMemory(link,at,1)[0]
            Check("Key {0}, through control.py".format(keys or "none"),seen == want,hex(seen))
        Check("The cartridge that is in",bytes.fromhex(link.Command("CART").split(" ")[-1]) == b"/p.a26",link.Command("CART"))
        link.Command("PORT","0","5")
        link.Command("CART","/g.a26".encode().hex());time.sleep(0.4)
        link.Command("GUN","50","64","0");time.sleep(0.3)
        a = control.ReadMemory(link,0x80,1)[0];time.sleep(0.2);b = control.ReadMemory(link,0x80,1)[0]
        Check("The light gun sees the picture",a != b,"{0} {1}".format(a,b))
    finally: p.terminate();p.wait()

def Games(where):
    for name in sorted(n for n in glob.glob(os.path.join(glob.escape(where),"*")) if n.lower().endswith((".a26",".a78",".bin",".zip"))):
        with tempfile.TemporaryDirectory() as work:
            r = subprocess.run([ PROGRAM,"-storage",work,"-headless","-speed","0","-frames","600","-load",name,"-report" ],stdout = subprocess.PIPE,stderr = subprocess.DEVNULL)
            text = r.stdout.decode("latin-1")
            Check(os.path.basename(name)[:60],r.returncode == 0 and "colours " in text and int(text.split("colours ")[1].split(" ")[0]) > 1,text[-80:])

if __name__ == "__main__":
    os.environ.update(SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy")
    for part in (Processor,Timer,Picture,Sound,Boards,Plugged,Maria,Boards7,Plugged7,Files,Control):
        with tempfile.TemporaryDirectory() as work: part(work)
    if len(sys.argv) > 1: Games(sys.argv[1])
    print("{0} wrong".format(wrong))
    sys.exit(wrong != 0)
