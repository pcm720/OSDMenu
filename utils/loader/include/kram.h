#ifndef _KRAM_H_
#define _KRAM_H_

#include <stdint.h>

#define KRAM_TEXT __attribute__((section(".text.kram")))
#define KRAM_BSS __attribute__((section(".bss.kram")))

// Memory wipe ranges (defined in linkfile)
extern char KMEM_WIPE_START_ADDR[];
extern char KMEM_WIPE_END_ADDR[];
extern char LOADER_WIPE_START_ADDR[];
extern char LOADER_WIPE_END_ADDR[];
extern char USER_MEM_START_ADDR[];

// FlushCache syscall wrapper in KRAM
void KRAM_FlushCache(int32_t operation);

// ExecPS2 syscall wrapper in KRAM
int32_t _KRAM_ExecPS2(void *entry, void *gp, int argc, char *argv[]);

// Performs the final exec from thread 1
// Returns an error if setup fails.
int KRAM_ExecPS2(void *entry, void *gp, int argc, char *argv[]);

#endif
