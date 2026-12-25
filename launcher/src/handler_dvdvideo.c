#include "common.h"
#include "dprintf.h"
#include "dvdvideo.h"
#include "handlers.h"
#include "init.h"
#include <errno.h>
#include <libcdvd-common.h>
#include <ps2sdkapi.h>
#include <string.h>

// Handles the DVD Player path override
int handleDVDVideo(int argc, char *argv[]) {
  char *arg;
  for (int i = 0; i < argc; i++) {
    arg = argv[i];
    if ((arg == NULL) || (arg[0] != '-'))
      continue;
    arg++;

    if (!strncmp("dvdplayer", arg, 9)) {
      char *path = strchr(arg, '=');
      if (path) {
        path++;
        settings.dvdPlayerPath = strdup(path);
      }
    } else if (!strncmp("esr", arg, 3)) {
      char *path = strchr(arg, '=');
      if (path) {
        path++;
        settings.esrLauncherPath = strdup(path);
      }
    }
  }
  return startDVDVideo(0);
}

// Starts the DVD Player from a custom path, memory card update or ROM
int startDVDVideo(int skipInit) {
  if (!skipInit) {
    int res = initModules(Device_Basic | Device_CDROM);
    if (res)
      return res;
  }

  sceCdInit(SCECdINIT);
  // Wait until the drive is ready
  sceCdDiskReady(0);
  int discType = sceCdGetDiskType();

  if ((discType >= SCECdNODISC) && (discType < SCECdUNKNOWN)) {
    msg("\n\nWaiting for DVD Video disc\n");
    while ((discType >= SCECdNODISC) && (discType < SCECdUNKNOWN)) {
      sleep(1);
      discType = sceCdGetDiskType();
    }
  }

  discType = sceCdGetDiskType();
  if (discType != SCECdDVDV) {
    msg("DVD ERROR: Unsupported disc type\n");
    sceCdInit(SCECdEXIT);
    return -EINVAL;
  }

  DPRINTF("DVD: Checking for ESR\n");
  if (checkESR()) {
    sceCdInit(SCECdEXIT);
    if (settings.esrLauncherPath && strcmp(settings.esrLauncherPath, "dvd") && strncmp(settings.esrLauncherPath, "cdrom", 5)) {
      char *argv[] = {settings.esrLauncherPath};
      int res = launchPath(1, argv);
      msg("ERROR: DVD: Failed to launch ESR at %s: %d\n", settings.esrLauncherPath, res);
    } else
      msg("ERROR: ESR launcher path not set\n");
    return -EINVAL;
  }

  DPRINTF("DVD: Non-ESR disc, launching a DVD Player\n");
  if (settings.dvdPlayerPath && strcmp(settings.dvdPlayerPath, "dvd") && strncmp(settings.dvdPlayerPath, "cdrom", 5)) {
    DPRINTF("DVD: Using custom DVD Player path: %s\n", settings.dvdPlayerPath);
    char *argv[] = {settings.dvdPlayerPath};
    int res = launchPath(1, argv);
    msg("ERROR: DVD: Failed to launch player at %s: %d\n", settings.dvdPlayerPath, res);
    return res;
  }

  shutdownDEV9();

  // Check if there is a DVD Player update on the memory card
  char *updatePath = findDVDPlayerUpdate();
  if (updatePath) {
    char *playerArgv[] = {updatePath};
    LoadOptions opts = {.argc = 1, .argv = playerArgv};
    return loadELF(&opts);
  }

  // Fallback to the ROM1 player
  int res = bootROMDVDPlayer();
  if (res == -ENOENT)
    msg("DVD ERROR: No built-in DVD Player or memory card update found\n");
  return res;
}
