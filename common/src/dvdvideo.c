#include "dvdvideo.h"
#include "dprintf.h"
#include <errno.h>
#include <fcntl.h>
#include <kernel.h>
#include <libcdvd-common.h>
#include <loadfile.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

char *findDVDPlayerUpdate() {
  static char path[] = "mcX:/BXEXEC-DVDPLAYER/dvdplayer.elf";
  char romver[5];
  int fd = open("rom0:ROMVER", O_RDONLY);
  if (fd < 0)
    return NULL;

  int res = read(fd, romver, sizeof(romver));
  close(fd);
  if (res != sizeof(romver))
    return NULL;

  switch (romver[4]) {
  case 'C': // China
    path[6] = 'C';
    break;
  case 'E': // Europe
    path[6] = 'E';
    break;
  case 'H': // Asia
  case 'A': // USA
    path[6] = 'A';
    break;
  default: // Japan
    path[6] = 'I';
  }

  for (int slot = '0'; slot <= '1'; slot++) {
    path[2] = slot;
    fd = open(path, O_RDONLY);
    if (fd >= 0) {
      close(fd);
      return path;
    }
  }
  return NULL;
}

int bootROMDVDPlayer() {
  int fd = open("rom1:DVDID", O_RDONLY);
  if (fd < 0) {
    // rom1: may not be registered after the IOP reset
    SifLoadModule("rom0:ADDDRV", 0, NULL);
    fd = open("rom1:DVDID", O_RDONLY);
    if (fd < 0)
      return -ENOENT;
  }
  close(fd);

  char *argv[] = {"-k rom1:EROMDRV", "-m erom0:UDFIO", "-x erom0:DVDELF"};
  LoadExecPS2("moduleload2 rom1:UDNL rom1:DVDCNF", 3, argv);
  return -EIO;
}

int checkESR() {
  static uint8_t buf[2112] __attribute__((aligned(64)));
  sceCdRMode mode = {5, SCECdSpinNom, SCECdSecS2048, 0};

  if (!sceCdReadDVDV(14, 1, buf, &mode))
    return 0;
  sceCdSync(0);
  if (sceCdGetError() != SCECdErNO)
    return 0;

  // Check for ESR magic
  if (!memcmp(&buf[37], "+NSR", 4)) {
    return 1;
  }
  return 0;
}
