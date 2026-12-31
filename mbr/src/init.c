#include "init.h"
#include "dprintf.h"
#include <fcntl.h>
#include <iopcontrol.h>
#include <iopheap.h>
#include <kernel.h>
#include <loadfile.h>
#include <ps2sdkapi.h>
#include <sbv_patches.h>
#include <sifrpc.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <syscallnr.h>
#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <fileio.h>
#include <hdd-ioctl.h>

// Number of attempts initModules() will wait for hdd0 before returning
#define DELAY_ATTEMPTS 60

// Macros for loading embedded IOP modules
#define IRX_DEFINE(mod)                                                                                                                              \
  extern unsigned char mod##_irx[] __attribute__((aligned(16)));                                                                                     \
  extern uint32_t size_##mod##_irx

#define IRX_LOAD(mod, argLen, argStr, canFail)                                                                                                       \
  ret = SifExecModuleBuffer(mod##_irx, size_##mod##_irx, argLen, argStr, &iopret);                                                                   \
  if (!canFail) {                                                                                                                                    \
    if (ret < 0)                                                                                                                                     \
      return -1;                                                                                                                                     \
    if (iopret == 1)                                                                                                                                 \
      return -1;                                                                                                                                     \
  }

IRX_DEFINE(iomanX);
IRX_DEFINE(secrsif);
IRX_DEFINE(fileXio);
IRX_DEFINE(ps2dev9);
IRX_DEFINE(bdm);
IRX_DEFINE(bdmfs_fatfs);
IRX_DEFINE(ata_bd);
IRX_DEFINE(ps2hdd_osd);
IRX_DEFINE(ps2fs);
IRX_DEFINE(dvrdrv);
IRX_DEFINE(dvrmisc);
IRX_DEFINE(rmmanx);

int loadRemoteModules(void) {
  int ret;
  int iopret;

  IRX_LOAD(dvrdrv, 0, NULL, 0)
  IRX_LOAD(dvrmisc, 0, NULL, 0)
  IRX_LOAD(rmmanx, 0, NULL, 0)
  return 0;
}

// ps2hdd module arguments. Up to 4 descriptors, 20 buffers
static char ps2hddArguments[] = "-o"
                                "\0"
                                "4"
                                "\0"
                                "-n"
                                "\0"
                                "20";
// ps2fs module arguments. Up to 2 mounts, 10 descriptors, 40 buffers
char ps2fsArguments[] = "-m"
                        "\0"
                        "2"
                        "\0"
                        "-o"
                        "\0"
                        "10"
                        "\0"
                        "-n"
                        "\0"
                        "40";

// Used to prevent patching FileIO twice
static int reinit = 0;

// Loads IOP modules
int initModules(TargetDevice device) {
  sceSifInitRpc(0);
  while (!SifIopReset("", 0)) {
  };
  while (!SifIopSync()) {
  };

  sceSifInitRpc(0);

  // Apply patches required to load executables from EE RAM
  sbv_patch_enable_lmb();
  sbv_patch_disable_prefix_check();
  if (!reinit) {
    sbv_patch_fileio();
    reinit = 1;
  }

  int ret = 0;
  int iopret = 0;
  IRX_LOAD(iomanX, 0, NULL, 0)
  IRX_LOAD(fileXio, 0, NULL, 0)
  IRX_LOAD(secrsif, 0, NULL, 0)
  IRX_LOAD(ps2dev9, 0, NULL, 0)
  if ((device == Target_Default) || (device == Target_XFROM)) {
    // Load XFROM modules
    SifLoadModule("rom0:PFLASH", 0, NULL);
    SifLoadModule("rom0:PXFROMMAN", 0, NULL);
  }
  if ((device == Target_Default) || (device == Target_HDD)) {
    // BDM + APA modules
    IRX_LOAD(bdm, 0, NULL, 0)
    IRX_LOAD(bdmfs_fatfs, 0, NULL, 0)
    IRX_LOAD(ata_bd, 0, NULL, 0)
    sleep(1); // Delay to prevent ps2hdd module from hanging
    IRX_LOAD(ps2hdd_osd, sizeof(ps2hddArguments), ps2hddArguments, 0)
    IRX_LOAD(ps2fs, sizeof(ps2fsArguments), ps2fsArguments, 0)
  }
  // SIO2 device modules
  if ((ret = SifLoadModule("rom0:SIO2MAN", 0, NULL)) < 0)
    return ret;
  if ((ret = SifLoadModule("rom0:MCMAN", 0, NULL)) < 0)
    return ret;
  if ((ret = SifLoadModule("rom0:MCSERV", 0, NULL)) < 0)
    return ret;
  if ((ret = SifLoadModule("rom0:PADMAN", 0, NULL)) < 0)
    return ret;
  // rom1 module
  SifLoadModule("rom0:ADDDRV", 0, NULL); // Can fail on earlier systems

  fileXioInit();
  if ((device == Target_Default) || (device == Target_HDD)) {
    // Wait for IOP to initialize device drivers
    for (int attempts = 0; attempts < DELAY_ATTEMPTS; attempts++) {
      ret = open("hdd0:", O_RDONLY | O_DIRECTORY);
      if (ret >= 0) {
        close(ret);
        return 0;
      }

      sleep(1);
    }
  }
  return -1;
}

// Disables the Macrovision protection by pre-patching arguments to SetGsHParam
// Works on other consoles, but only required on PSX because it's enforced for all content, including games
//
// Based on code by asmblur
// Thanks to l_oliveira for proposing this patch
extern const uint32_t psx_video_hook_start[];
__attribute__((used, noipa)) static void psxVideoHook(void) {
  __asm__ volatile(".set push\n"
                   ".set noat\n"
                   ".set noreorder\n"
                   ".globl psx_video_hook_start\n"
                   "psx_video_hook_start:\n"
                   "    addiu  $at, $zero, 0x83\n"
                   "    bne    $a3, $at, 1f\n"
                   "    daddiu $at, $zero, 0x300\n"
                   "    lui    $at, 0xbf80\n"
                   "    lw     $at, 0x1450($at)\n"
                   "    bgez   $at, 1f\n"
                   "    daddiu $at, $zero, 0x2000\n"
                   "    lui    $at, 0xc000\n"
                   "1:\n"
                   "    movz   $at, $zero, $a0\n"
                   ".if (. - psx_video_hook_start) != 0x24\n"
                   ".error \"Unexpected PSX video hook jump offset\"\n"
                   ".endif\n"
                   "    jr     $ra\n"
                   "     or    $a0, $a0, $at\n"
                   ".if (. - psx_video_hook_start) != 0x2c\n"
                   ".error \"Unexpected PSX video hook size\"\n"
                   ".endif\n"
                   ".set pop\n");
}

void installPSXVideoFix(void) {
  // Place the hook at 0x80000e00
  uint8_t *const targetAddr = (uint8_t *)0x80000e00;

  // Enter the kernel mode
  DIntr();
  ee_kmode_enter();

  // Get the original handler
  uintptr_t originalHandler = (uintptr_t)GetSyscallHandler(__NR_SetGsHParam);
  int isInstalled = originalHandler != (uintptr_t)targetAddr;
  if (!isInstalled)
    goto out;

  // Copy the payload to the target address
  memcpy(targetAddr, psx_video_hook_start, 0x2c);
  // Patch in the jump address
  *(uint32_t *)(targetAddr + 0x24) = 0x08000000 | ((originalHandler >> 2) & 0x03ffffff);

out:
  // Exit kernel mode
  ee_kmode_exit();
  EIntr();
  FlushCache(0);
  FlushCache(2);

  if (isInstalled)
    // Replace the syscall
    SetSyscall(__NR_SetGsHParam, targetAddr);

  DPRINTF("PSX video hook %s\n", (isInstalled) ? "installed" : "already installed");
}
