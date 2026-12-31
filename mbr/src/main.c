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
#include <librm.h>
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
static TriggerType readPad(int useRemote);

int main(int argc, char *argv[]) {
  // Initialize IOP modules
  int res = 0;
  if ((res = initModules(Target_Default))) {
    fatalMsg("Failed to initialize IOP modules");
    char *args[] = {"BootError"};
    ExecOSD(1, args);
    return res;
  }

  int skipFsck = 0;
  if (argc > 1 && !strcmp(argv[0], "rom0:MBRBOOT")) {
    DPRINTF("Decrypting PSBBN MBR arguments\n");
    argv = decryptMBRBOOTArgs(&argc, argv);
  }

  // Check for SkipFsck
  for (int i = 0; i < argc; i++) {
    if (argv[i] && !strcmp(argv[i], "SkipFsck"))
      skipFsck = 1;
  }
  if (!skipFsck) {
    char *error = runFsck();
    if (error) {
      fatalMsg(error);
      shutdownDEV9();
      char *args[] = {"BootError"};
      ExecOSD(1, args);
      return -1;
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
  int useRemote = settings.isPSX && argc > 0 && argv[0] && !strcmp(argv[0], "xfrom:XFROMBOOT");
  TriggerType trigger = readPad(useRemote);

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

static uint16_t pollRemote(void) {
  struct remote_data rmdata = {0};
  RMMan_Read(1, 0, &rmdata);
  if (rmdata.status != RM_KEYPRESSED)
    return 0;

  // Support all PSX remote modes
  if ((rmdata.button & 0xff) == RM_DESR_MODE_2 || (rmdata.button & 0xff) == RM_DESR_MODE_3)
    rmdata.button = (rmdata.button & ~0xffu) | RM_DESR_MODE_1;

  int res = 0;
  switch (rmdata.button) {
  case RM_PS2_START:
  case RM_DESR_START:
    res |= PAD_START;
    break;
  case RM_PS2_SELECT:
  case RM_DESR_SELECT:
    res |= PAD_SELECT;
    break;
  case RM_PS2_CROSS:
  case RM_DESR_CROSS_BACK:
    res |= PAD_CROSS;
    break;
  case RM_PS2_CIRCLE:
  case RM_DVD_ENTER:
  case RM_DESR_ENTER:
  case RM_DESR_CIRCLE:
    res |= PAD_CIRCLE;
    break;
  case RM_PS2_SQUARE:
  case RM_DESR_SQUARE_VIEW:
    res |= PAD_SQUARE;
    break;
  case RM_PS2_TRIANGLE:
  case RM_DVD_RETURN:
  case RM_DESR_RETURN:
  case RM_DESR_TRIANGLE_OPTION:
    res |= PAD_TRIANGLE;
    break;
  case RM_PS2_UP:
  case RM_DESR_UP:
    res |= PAD_UP;
    break;
  case RM_PS2_LEFT:
  case RM_DESR_LEFT:
    res |= PAD_LEFT;
    break;
  case RM_PS2_RIGHT:
  case RM_DESR_RIGHT:
    res |= PAD_RIGHT;
    break;
  case RM_PS2_DOWN:
  case RM_DESR_DOWN:
    res |= PAD_DOWN;
    break;
  case RM_PS2_L1:
  case RM_DESR_L1_PREV:
    res |= PAD_L1;
    break;
  case RM_PS2_R1:
  case RM_DESR_R1_NEXT:
    res |= PAD_R1;
    break;
  case RM_PS2_L2:
  case RM_DESR_L2_SCAN_BACK:
    res |= PAD_L2;
    break;
  case RM_PS2_R2:
  case RM_DESR_R2_SCAN_FORW:
    res |= PAD_R2;
    break;
  case RM_PS2_L3:
  case RM_DESR_L3:
    res |= PAD_L3;
    break;
  case RM_PS2_R3:
  case RM_DESR_R3:
    res |= PAD_R3;
    break;
  }

  return res;
}

static int openRemote(void) {
  static char remoteBuffer[256] __attribute__((aligned(64)));
  DPRINTF("Loading remote modules\n");
  int res = loadRemoteModules();
  if (res != 0) {
    DPRINTF("Failed to load modules: %d\n", res);
    return 0;
  }

  res = RMMan_Init();
  if (res <= 0) {
    DPRINTF("Failed to init rmman: %d\n", res);
    return 0;
  }
  res = RMMan_Open(1, 0, remoteBuffer);
  if (res <= 0) {
    DPRINTF("Failed to open the remote: %d\n", res);
    RMMan_End();
  }
  return res > 0;
}

// Initializes the pad library and returns the button pressed.
static TriggerType readPad(int useRemote) {
  static char pad1Buf[256] __attribute__((aligned(64)));
  static char pad2Buf[256] __attribute__((aligned(64)));
  TriggerType t = TRIGGER_TYPE_AUTO;

  int isRemoteOpen = (useRemote && openRemote());
  int openResult[2] = {0, 0};

  DPRINTF("Initializing padman\n");
  int initResult = padInit(0);
  if (initResult != 1 && !isRemoteOpen)
    return t;

  DPRINTF("Opening controller ports\n");
  for (int attempt = 0; initResult == 1 && attempt < 10; attempt++) {
    openResult[0] = padPortOpen(0, 0, pad1Buf);
    openResult[1] = padPortOpen(1, 0, pad2Buf);
    if (openResult[0] == 1 || openResult[1] == 1)
      break;
  }
  if (openResult[0] != 1 && openResult[1] != 1 && !isRemoteOpen) {
    padEnd();
    return t;
  }

  // Give PADMAN time to publish fresh frames while checking both ports.
  for (int sample = 0; sample < 100; sample++) {
    for (int i = 0; i < 3; i++) {
      uint16_t paddata = 0;
      if (i == 2) {
        if (isRemoteOpen)
          paddata = pollRemote();
      } else {
        if (openResult[i] != 1)
          continue;

        struct padButtonStatus buttons = {.btns = 0xffff};
        int length = padRead(i, 0, &buttons);
        if (length >= 4) {
          paddata = (uint16_t)~buttons.btns;
        }
      }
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
    if (sample < 99)
      usleep(20000);
  }

exit:
  DPRINTF("Closing controller ports...\n");
  for (int i = 0; i < 2; i++) {
    if (openResult[i] == 1)
      padPortClose(i, 0);
  }
  if (initResult == 1)
    padEnd();
  if (isRemoteOpen) {
    RMMan_Close(1, 0);
    RMMan_End();
  }
  return t;
}
