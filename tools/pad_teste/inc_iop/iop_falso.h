/* O pouco do IOP que o driver ds34usb usa, para compilar no Linux (driver_falso.c faz as funcoes). */
#pragma once
#include <stdint.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
typedef struct { u32 lo, hi; } iop_sys_clock_t;
typedef struct { u32 attr, option; void (*thread)(void *); u32 stacksize, priority; } iop_thread_t;
typedef int SifRpcDataQueue_t, SifRpcServerData_t;
#define IRX_ID(a, b, c)
#define TH_C 0
#define MODULE_RESIDENT_END 0
#define MODULE_NO_RESIDENT_END 1
#define IOP_MUTEX_UNLOCKED 1
#define IOP_MUTEX_LOCKED 0
int CreateMutex(int v); int WaitSema(int s); int PollSema(int s); int SignalSema(int s); int iSignalSema(int s);
int SetAlarm(iop_sys_clock_t *c, unsigned (*f)(void *), void *a); int CancelAlarm(unsigned (*f)(void *), void *a);
int DelayThread(int us); int CreateThread(iop_thread_t *t); int StartThread(int t, void *a); int GetThreadId(void);
void SifInitRpc(int); void SifSetRpcQueue(void *, int); void SifRegisterRpc(void *, int, void *, void *, void *, void *, void *);
void SifRpcLoop(void *);
/* so para o modulo do jogo (teste_jogo.c) */
struct irx_export_table { int x; };
typedef struct { char name[8]; } iop_library_t;
#ifdef PADPROFILE_NO_IMPORTS
void mips_memcpy(void *, const void *, unsigned); void mips_memset(void *, int, unsigned);
#endif
