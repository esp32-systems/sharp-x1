// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.h
//      Purpose :   Keys for the emulator itself, gamepads, and typing by itself
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

void INPInitialise(void);
void INPUpdate(void);                                                               // All the time,
void INPFrame(void);                                                                // and after each frame
void INPRestart(void);                                                              // Turn it off and on
void INPTypeWhenReady(const char *text);                                            // \\n in it is RETURN
bool INPStart(const char *name);                                                     // Put in a disk, or a tape, and restart
bool INPIsTape(const char *name);                                                   // (From what it is called)
