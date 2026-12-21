#ifndef _KRAM_H_
#define _KRAM_H_

#include <stdint.h>

#define KRAM_TEXT __attribute__((section(".text.kram")))
#define KRAM_BSS __attribute__((section(".bss.kram")))

// FlushCache syscall wrapper in KRAM
void KRAM_FlushCache(int32_t operation);

// ExecPS2 syscall wrapper in KRAM
int32_t _KRAM_ExecPS2(void *entry, void *gp, int argc, char *argv[]);

// Copies argv, wipes the main loader and calls _KRAM_ExecPS2
void KRAM_ExecPS2(void *entry, void *gp, int argc, char *argv[]);

#endif
