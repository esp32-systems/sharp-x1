#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the X1 in control.py.
#       Date :      27th December 2026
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

NAME = "the X1"
GREETING = "X1CONTROL"
ROMS = "sharp-x1"
HAS = "tape try turbo sound network profile regs load type joy"
FRAME_RATE = 50   # Or 60, for typing's time
REGISTERS = [ "AF","BC","DE","HL","IX","IY","SP","PC","AF'","BC'","DE'","HL'","I","R","IM","IFF" ]
FLAGS = ("AF","SZ5H3PNC")
JOYSTICK = { "left":1,"right":2,"up":4,"down":8,"fire":16,"fire2":32 }
DRIVES = { "0":"0","1":"1","2":"2","3":"3" }
START_DIRECTORY = "/software/sharp-x1"

@Command("reset [model]","turn it off and on, perhaps as another : x1 or turbo",words = (0,1))
def ResetCommand(link,storage,words,args):
    models = [ "x1","turbo" ]
    if len(words) > 1 or (words and words[0].lower() not in models): raise ControlError("reset [" + " | ".join(models) + "]")
    link.Command("RESET",*[ "{0:X}".format(models.index(w.lower())) for w in words ])

@Command("resetkey","press the reset button","input")
def ResetkeyCommand(link,storage,words,args):
    link.Command("RESETKEY")

@Command("start <file>","put in a disk, or a tape, that is on the storage, and restart","media",words = (1,1))
def StartCommand(link,storage,words,args):
    isTape = words[0].lower().endswith((".tap",".wav"))
    link.Command("DISK","0",Name("-" if isTape else words[0]),timeout = 60)
    if isTape: link.Command("TAPE",Name(words[0]),timeout = 60)
    link.Command("RESET")
