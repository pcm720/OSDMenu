#include "common.h"
#include "config.h"
#include "crypto.h"
#include "disc.h"
#include "dprintf.h"
#include "handlers.h"
#include "hdd.h"
#include "init.h"
#include <fcntl.h>
#include <kernel.h>
#include <libpad.h>
#include <ps2sdkapi.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// Placeholder entrypoint function for the PS2SDK crt0, to be placed at
// 0x100000. Jumps to the actual entrypoint (__start)
__attribute__((weak)) void __start();
__attribute__((noreturn)) void __entrypoint() {
  asm volatile("# Jump to crt0 __start \n"
               "j      %0              \n"
               :
               : "Csy"(__start)
               :);
  __builtin_unreachable();
}

// Reduce binary size by disabling unneeded functionality
void _libcglue_timezone_update() {}
void _libcglue_rtc_update() {}
PS2_DISABLE_AUTOSTART_PTHREAD();

// Initiailizes the pad library and returns the button pressed
TriggerType readPad();

int main(int argc, char *argv[]) {
  // Initialize IOP modules
  int res = 0;
  if ((res = initModules(Target_Default))) {
    fatalMsg("Failed to initialize IOP modules");
    char *args[] = {"BootError"};
    ExecOSD(1, args);
    return res;
  }

  if (argc > 1) {
    if (!strcmp(argv[0], "rom0:MBRBOOT")) {
      DPRINTF("Decrypting PSBBN MBR arguments\n");
      argv = decryptMBRBOOTArgs(&argc, argv);
    }

    // Check if filesystems need checking
    if (strcmp(argv[1], "SkipFsck")) {
      res = isFsckRequired();
      if (res != 0) {
        if (res < 0)
          fatalMsg("Failed to launch the fsck utility to check the hard drive "
                   "for errors");
        else {
          // Run fsck
          runFsck();
          // Fail to OSD
          fatalMsg("Failed to launch the fsck utility to check the hard drive "
                   "for errors");
        }

        // Fail to OSDSYS
        shutdownDEV9();
        char *args[] = {"BootError"};
        ExecOSD(1, args);
      }
    }
  }

  if ((res = loadConfig()))
    DPRINTF("WARN: Failed to load the config file: %d, will use defaults\n", res);

  if (settings.isPSX)
    installPSXVideoFix();

  initializeOSDConfig();

  // Handle OSD arguments when there are any additional arguments when running
  // as rom0:MBRBOOT or rom0:HDDBOOT
  if ((argc > 1) && (!strcmp(argv[0], "rom0:MBRBOOT") || !strcmp(argv[0], "rom0:HDDBOOT")) && (strlen(argv[1]) > 0))
    return handleOSDArgs(argc, argv);

  // Else, read controller inputs
  TriggerType trigger = readPad();

  // Handle paths
  launchPath *lpath = settings.paths;
  linkedStr *lstr;
  int argIdx = 0;
  while (lpath != NULL) {
    if (lpath->trigger != trigger) {
      lpath = lpath->next;
      continue;
    }
    lstr = lpath->paths;

    DPRINTF("Found an entry for trigger %d: argc is %d\n", lpath->trigger, lpath->argCount);

    // Assemble argv
    char **args = malloc(sizeof(char **) * (lpath->argCount + 2)); // Reserve two more for argv[0] and
                                                                   // possible HOSDMenu -mbrboot flag
    args[0] = strdup(lstr->str);
    argIdx = 1; // Reused as argc
    if (lpath->argCount > 0) {
      linkedStr *arg = lpath->args;
      while (arg != NULL) {
        args[argIdx++] = strdup(arg->str);
        arg = arg->next;
      }
    }

    // Try all defined paths
    while (lstr != NULL) {
      DPRINTF("Trying path %s\n", args[0]);
      res = handleConfigPath(argIdx, args);
      DPRINTF("Failed to start: %d\n", res);
      lstr = lstr->next;
    }

    for (int i = 0; i < argIdx; i++)
      free(args[i]);
    free(args);

    lpath = lpath->next;
  }

  // Fallback to loading HOSDMenu/HOSDSYS/PSBBN, skipping the HDD Update check
  // to prevent boot loops
  DPRINTF("All paths were tried, falling back to OSD\n");
  char *args[] = {"SkipHdd"};
  execOSD(1, args);
}

// Initiailizes the pad library and returns the button pressed
TriggerType readPad() {
  static char pad1Buf[256] __attribute__((aligned(64)));
  static char pad2Buf[256] __attribute__((aligned(64)));
  TriggerType t = TRIGGER_TYPE_AUTO;
  struct padButtonStatus buttons;
  uint32_t paddata = 0;

  int res = padInit(0);
  if (res != 1)
    return t;

  int retries = 10;
  while (retries--) {
    res = padPortOpen(0, 0, pad1Buf) | padPortOpen(1, 0, pad2Buf);
    if (res != 0)
      goto ready;
  }
  padEnd();
  return t;

ready:
  for (int i = 0; i < 2; i++) {
    retries = 5;
    while ((res = padGetState(i, 0))) {
      switch (res) {
      case PAD_STATE_DISCONN:
      case PAD_STATE_STABLE:
      case PAD_STATE_FINDCTP1:
        goto next;
      case PAD_STATE_ERROR:
        // Some PSX consoles have issues initializing the pad instantly
        // Spamming padGetState without any delay results in padRead always returning 0
        if (retries == 0)
          goto next;
        retries--;
        sleep(1);
      default:
        continue;
      }
    }
  next:
  }

  retries = 10;
  while (retries--) {
    for (int i = 0; i < 2; i++) {
      if ((res = padRead(i, 0, &buttons)) != 0) {
        paddata = (0xffff ^ buttons.btns) & ~paddata;
        if (paddata & PAD_START) {
          t = TRIGGER_TYPE_START;
          goto exit;
        }
        if (paddata & PAD_SELECT) {
          t = TRIGGER_TYPE_SELECT;
          goto exit;
        }
        if (paddata & PAD_TRIANGLE) {
          t = TRIGGER_TYPE_TRIANGLE;
          goto exit;
        }
        if (paddata & PAD_CIRCLE) {
          t = TRIGGER_TYPE_CIRCLE;
          goto exit;
        }
        if (paddata & PAD_CROSS) {
          t = TRIGGER_TYPE_CROSS;
          goto exit;
        }
        if (paddata & PAD_SQUARE) {
          t = TRIGGER_TYPE_SQUARE;
          goto exit;
        }
        if (paddata & PAD_UP) {
          t = TRIGGER_TYPE_UP;
          goto exit;
        }
        if (paddata & PAD_DOWN) {
          t = TRIGGER_TYPE_DOWN;
          goto exit;
        }
        if (paddata & PAD_LEFT) {
          t = TRIGGER_TYPE_LEFT;
          goto exit;
        }
        if (paddata & PAD_RIGHT) {
          t = TRIGGER_TYPE_RIGHT;
          goto exit;
        }
        if (paddata & PAD_L1) {
          t = TRIGGER_TYPE_L1;
          goto exit;
        }
        if (paddata & PAD_L2) {
          t = TRIGGER_TYPE_L2;
          goto exit;
        }
        if (paddata & PAD_R1) {
          t = TRIGGER_TYPE_R1;
          goto exit;
        }
        if (paddata & PAD_R2) {
          t = TRIGGER_TYPE_R2;
          goto exit;
        }
      }
    }
  }

exit:
  padPortClose(0, 0);
  padPortClose(1, 0);
  padEnd();
  return t;
}
