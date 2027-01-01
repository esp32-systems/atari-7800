#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the Atari 7800 and 2600 in control.py.
#       Date :      28th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

from control import *

NAME = "the Atari"
GREETING = "ATARI7800CONTROL"
ROMS = "atari-7800"
HAS = "try sound network profile load joy"
REGISTERS = [ "A","X","Y","S","P","PC" ]
FLAGS = ("P","NV-BDIZC")
JOYSTICK = { "fire":1,"b":2,"select":4,"reset":8,"up":16,"down":32,"left":64,"right":128 }
PLAYERS = { "1":"0","2":"1","3":"2","4":"3" }
START_DIRECTORY = "/software/atari-7800"
REGIONS = [ "ntsc","pal","secam","auto" ]
PORTS = [ "nothing","joystick","paddles","keypad","driving","gun","trackball","auto" ]
KEYPAD = "123456789*0#"
SWITCHES = { "bw":1,"left":2,"right":4 }

@Command("cart [name | -]","what cartridge is in, and its board, or change it","media",(0,1))
def Cart(link,storage,words,args):
    is7800,board,name = (link.Command("CART",*[ Given(w) for w in words ],timeout = 60) + "  ").split(" ")[:3]
    ShowIn("cartridge","{0}, for the {1}, board {2}".format(Text(name),"7800" if is7800 == "1" else "2600",Text(board)) if name else "")

@Command("start <file>","put in a cartridge that is on the storage, and start it","media",(1,1))
def Start(link,storage,words,args):
    link.Command("CART",Name(words[0]),timeout = 60)

@Command("reset","turn it off and on (the console's own Reset is: joy reset)")
def Reset(link,storage,words,args): link.Command("RESET")

@Command("region [ntsc | pal | secam | auto]","show or set whose television it is for (auto : as the cartridge is)",words = (0,1))
def Region(link,storage,words,args):
    if words and words[0].lower() not in REGIONS: raise ControlError("usage : region [ntsc | pal | secam | auto]")
    wanted,name = link.Command("REGION",*[ str(REGIONS.index(w.lower())) for w in words ]).split(" ",1)
    print(name + (", as the cartridge is" if REGIONS[int(wanted,16)] == "auto" else ""))

@Command("port <left | right> [what]","show or set what is plugged in : joystick, paddles, keypad, driving, gun, trackball, nothing, auto","input",(1,2))
def Port(link,storage,words,args):
    if words[0] not in ("left","right") or (len(words) > 1 and words[1].lower() not in PORTS): raise ControlError("usage : port <left | right> [" + " | ".join(PORTS) + "]")
    wanted,_,name = link.Command("PORT","0" if words[0] == "left" else "1",*[ str(PORTS.index(w.lower())) for w in words[1:] ]).split(" ",2)
    print(name + (", as the cartridge needs" if PORTS[int(wanted,16)] == "auto" else ""))

@Command("switches [bw] [left] [right] | none","show or set the switches : black and white (a 7800's pause), and a difficulty at A","input",(0,3))
def Switches(link,storage,words,args):
    if any(w not in SWITCHES for w in words) and words != [ "none" ]: raise ControlError("usage : switches [bw] [left] [right] | none")
    now = int(link.Command("SWITCHES",*([ "{0:X}".format(sum(SWITCHES.get(w,0) for w in words)) ] if words else [])),16)
    print(" ".join(k for k,v in SWITCHES.items() if now & v) or "none")

@Command("keypad <left | right> <keys | ->","press keys of a keypad (0-9 * #), for a moment","input",(2,2))
def Keypad(link,storage,words,args):
    if words[0] not in ("left","right") or any(k not in KEYPAD for k in words[1]): raise ControlError("usage : keypad <left | right> <keys>")
    port = "0" if words[0] == "left" else "1"
    for k in words[1]:
        link.Command("KEYPAD",port,"{0:X}".format(1 << KEYPAD.index(k)));time.sleep(0.15)
        link.Command("KEYPAD",port,"0");time.sleep(0.1)

@Command("paddle <1-4> <percent>","turn a paddle : 0 is all the way to the left","input",(2,2))
def Paddle(link,storage,words,args): link.Command("PADDLE",str(int(words[0]) - 1),"{0:X}".format(int(words[1])))

@Command("gun <across> <down> [pull]","point the light gun (0-319, 0-239), and pull its trigger","input",(2,3))
def Gun(link,storage,words,args):
    at = [ "{0:X}".format(int(w)) for w in words[:2] ]
    link.Command("GUN",*at,"1" if len(words) > 2 else "0")
    if len(words) > 2:
        time.sleep(0.15)
        link.Command("GUN",*at,"0")

@Command("regs [reg=value ...]","show the registers, or change them (A X Y S P PC)","memory",(0,MANY))
def Registers(link,storage,words,args):
    SetRegisters(link,words)
    ShowRegisters(link,link.Command("REGS").split())
