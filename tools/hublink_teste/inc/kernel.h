#pragma once
#include "tamtypes.h"
typedef struct { int status; void *func; void *stack; int stack_size; void *gp_reg; int initial_priority; int current_priority; u32 attr; u32 option; } ee_thread_t;
typedef struct { int count; int max_count; int init_count; int wait_threads; u32 attr; u32 option; } ee_sema_t;
int CreateThread(ee_thread_t *t); int StartThread(int id, void *arg); void ExitThread(void);
int TerminateThread(int id); int DeleteThread(int id);
int CreateSema(ee_sema_t *s); int WaitSema(int id); int SignalSema(int id);
