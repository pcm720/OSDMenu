/*
# _____     ___ ____     ___ ____
#  ____|   |    ____|   |        | |____|
# |     ___|   |____ ___|    ____| |    \    PS2DEV Open Source Project.
#-----------------------------------------------------------------------
# (c) 2020 Francisco Javier Trujillo Mata <fjtrujy@gmail.com>
# Licenced under Academic Free License version 2.0
# Review ps2sdk README & LICENSE files for further details.
#
# Rewritten to support loading ELFs from memory, handle IOPRP images and handle DEV9 shutdown
*/

#include "kram.h"
#include <kernel.h>
#include <stddef.h>
#include <syscallnr.h>

//
// KRAM loader code
//

#define KRAM_MAX_ARGS 16
#define KRAM_ARG_BUF_SIZE 640

KRAM_BSS static struct {
  void *entry;
  void *gp;
  int argc;
  char **argv;
  // argv storage
  char argBuf[KRAM_ARG_BUF_SIZE];
  char *argPtrs[KRAM_MAX_ARGS];
} execThreadData;

// The stack can be left in the main loader region to save space
// as it's only used until the last memory wipe
static unsigned char execThreadStack[2048] __attribute__((aligned(16)));

// Syscall wrappers that remain usable after the main region wipe
KRAM_TEXT void KRAM_FlushCache(int32_t operation) {
  register s32 a0 asm("a0") = operation;
  asm volatile("li $3, %[nr]; syscall" : "+r"(a0) : [nr] "n"(__NR_FlushCache) : "v1", "memory");
}

KRAM_TEXT int32_t _KRAM_ExecPS2(void *entry, void *gp, int num_args, char *args[]) {
  register void *a0 asm("a0") = entry;
  register void *a1 asm("a1") = gp;
  register int a2 asm("a2") = num_args;
  register char **a3 asm("a3") = args;
  register s32 result asm("v0");
  asm volatile("li $3, %[nr]; syscall" : "=r"(result), "+r"(a0), "+r"(a1), "+r"(a2), "+r"(a3) : [nr] "n"(__NR__ExecPS2) : "v1", "memory");
  return result;
}

static int copyArgs(char *dstBuf, int bufSize, char **dstArgv, int maxArgs, int num_args, char *args[]) {
  int argc = num_args;
  int i, copied = 0;
  char *dst = dstBuf;
  char *bufEnd = dstBuf + bufSize;

  if (argc > maxArgs)
    argc = maxArgs;
  if (argc <= 0 || !args)
    return 0;

  for (i = 0; i < argc; i++) {
    const char *src = args[i] ? args[i] : "";
    char *start = dst;
    while (*src && dst < bufEnd - 1)
      *dst++ = *src++;
    if (dst >= bufEnd - 1)
      break;
    *dst++ = '\0';
    dstArgv[copied++] = start;
  }
  return copied;
}

static inline __attribute__((always_inline)) void wipeMemory(uint32_t start, uint32_t end) {
  for (uint32_t i = start; i < end; i += 64) {
    __asm__ __volatile__("\tsq $0, 0(%0) \n"
                         "\tsq $0, 16(%0) \n"
                         "\tsq $0, 32(%0) \n"
                         "\tsq $0, 48(%0) \n" ::"r"(i)
                         : "memory");
  }
}

// Main exec function
KRAM_TEXT static __attribute__((noreturn)) void execPS2(void *arg) {
  // Copy the arguments into KRAM storage before wiping the main region
  execThreadData.argc =
      copyArgs(execThreadData.argBuf, KRAM_ARG_BUF_SIZE, execThreadData.argPtrs, KRAM_MAX_ARGS, execThreadData.argc, execThreadData.argv);
  execThreadData.argv = execThreadData.argc ? execThreadData.argPtrs : NULL;

  wipeMemory((uint32_t)KMEM_WIPE_START_ADDR, (uint32_t)KMEM_WIPE_END_ADDR);
  wipeMemory((uint32_t)LOADER_WIPE_START_ADDR, (uint32_t)LOADER_WIPE_END_ADDR);

  KRAM_FlushCache(0);
  KRAM_FlushCache(2);
  _KRAM_ExecPS2(execThreadData.entry, execThreadData.gp, execThreadData.argc, execThreadData.argv);
  __builtin_trap();
}

// ExecPS2 keeps the caller's thread ID.
// Some games assume their main thread is thread 1, so we'll try to match that
int KRAM_ExecPS2(void *entry, void *gp, int argc, char *argv[]) {
  execThreadData.entry = entry;
  execThreadData.gp = gp;
  execThreadData.argc = argc;
  execThreadData.argv = argv;

  if (GetThreadId() == 1)
    // Run ExecPS2 directly
    execPS2(NULL);

  // Terminate thread with ID 1
  TerminateThread(1);
  DeleteThread(1);

  ee_thread_t thread = {0};
  thread.func = execPS2;
  thread.stack = execThreadStack;
  thread.stack_size = sizeof(execThreadStack);
  thread.gp_reg = &_gp;
  thread.initial_priority = 0;
  // Keep creating threads until the kernel allocates us ID 1
  int tid;
  while (1) {
    tid = CreateThread(&thread);
    if (tid < 0)
      return tid;
    if (tid == 1)
      break;
    DeleteThread(tid);
  }

  int ret = StartThread(tid, NULL);
  if (ret < 0) {
    DeleteThread(1);
    return ret;
  }

  // The rest will be executed in the exec thread
  ExitDeleteThread();
  __builtin_unreachable();
}
