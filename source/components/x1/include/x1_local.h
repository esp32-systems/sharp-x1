// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x1_local.h
//      Purpose :   What the parts of the machine have for each other
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define CTCS            (2)
enum { CTC_TURBO,CTC_FM };
enum { INT_SIO,INT_DMA,INT_CTC,INT_KEY = INT_CTC + CTCS * 4,INT_COUNT };            // The most important first

//      x1_machine.c. Times are T-states since the start
uint8_t MCHIn(uint16_t port);
void MCHOut(uint16_t port,uint8_t data);
void MCHTakeTime(int cycles);                                                       // The Z80 has lost these
const uint8_t *MCHKanji(void);                                                      // 32 bytes for each, or NULL
bool DSKRequest(void);                                                              // It has a byte, or wants one
int64_t DSKNext(void);                                                              // When it will next do something
//      x1_turbo.c
void INTRequest(int which,int vector);
uint8_t INTAcknowledge(void);
void INTReturn(void);
uint8_t CTCRead(int n,int channel,int64_t now);
void CTCWrite(int n,int channel,uint8_t data,int64_t now);
uint8_t DMARead(void);
void DMAWrite(uint8_t data);
uint8_t KANRead(int reg);
void KANWrite(int reg,uint8_t data);
uint8_t SIORead(int reg);
void SIOWrite(int reg,uint8_t data);
void TRBReset(void);
void TRBRun(int64_t now);                                                           // Move the counters on
void TRBUpdate(int64_t now);
int64_t TRBNext(void);
