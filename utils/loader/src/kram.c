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
#include <elf.h>
#include <iopcontrol.h>
#include <iopcontrol_special.h>
#include <kernel.h>
#include <libcdvd-common.h>
#include <loadfile.h>
#include <ps2sdkapi.h>
#include <sifrpc.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <syscallnr.h>
#include <unistd.h>

#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <fileio.h>
#include <hdd-ioctl.h>
#include <io_common.h>

//
// KRAM loader code
//

// Loader wipe range (defined in linkfile)
extern char LOADER_WIPE_START_ADDR[];
extern char LOADER_WIPE_END_ADDR[];

#define KRAM_MAX_ARGS 16
#define KRAM_ARG_BUF_SIZE 640

KRAM_BSS static char kramArgBuf[KRAM_ARG_BUF_SIZE] = {0};
KRAM_BSS static char *kramArgv[KRAM_MAX_ARGS] = {0};

// Syscall wrappers that remain usable after the bram wipe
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

KRAM_TEXT __attribute__((noreturn)) void KRAM_ExecPS2(void *entry, void *gp, int argc, char *argv[]) {
  int largc;
  char **largv;

  // Copy arguments
  largc = copyArgs(kramArgBuf, KRAM_ARG_BUF_SIZE, kramArgv, KRAM_MAX_ARGS, argc, argv);
  largv = largc ? kramArgv : NULL;

  // Wipe the loader memory
  uint32_t i;
  for (i = (uint32_t)LOADER_WIPE_START_ADDR; i < (uint32_t)LOADER_WIPE_END_ADDR; i += 64) {
    __asm__ __volatile__("\tsq $0, 0(%0) \n"
                         "\tsq $0, 16(%0) \n"
                         "\tsq $0, 32(%0) \n"
                         "\tsq $0, 48(%0) \n" ::"r"(i));
  }

  // Flush cache and call ExecPS2 using raw syscalls
  KRAM_FlushCache(0);
  KRAM_FlushCache(2);
  _KRAM_ExecPS2(entry, gp, largc, largv);
  __builtin_trap();
}
