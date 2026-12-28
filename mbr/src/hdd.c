#include "hdd.h"
#include "common.h"
#include "dprintf.h"
#include "init.h"
#include <errno.h>
#include <hdd-ioctl.h>
#include <loadfile.h>
#include <ps2sdkapi.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "fsck-ioctl.h"
#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <fileio.h>

extern unsigned char fsck_irx[] __attribute__((aligned(16)));
extern unsigned int size_fsck_irx;

// Puts HDD in idle mode and powers off the dev9 device
void shutdownDEV9() {
  // Unmount the partition (if mounted)
  umountPFS();
  // Immediately put HDDs into idle mode
  fileXioDevctl("hdd0:", HDIOC_IDLEIMM, NULL, 0, NULL, 0);
  fileXioDevctl("hdd1:", HDIOC_IDLEIMM, NULL, 0, NULL, 0);

  // Turn off dev9
  fileXioDevctl("dev9x:", DDIOC_OFF, NULL, 0, NULL, 0);
}

static int checkHDD(char partitionName[APA_IDMAX]) {
  int ret = fileXioDevctl("hdd0:", HDIOC_STATUS, NULL, 0, NULL, 0);
  if (ret != 0) {
    DPRINTF("HDIOC_STATUS failed\n");
    return -1;
  }

  if ((ret = fileXioDevctl("hdd0:", HDIOC_SMARTSTAT, NULL, 0, NULL, 0)) != 0) {
    DPRINTF("HDIOC_SMARTSTAT failed\n");
    return -1;
  }

  if ((ret = fileXioDevctl("hdd0:", HDIOC_GETSECTORERROR, NULL, 0, NULL, 0)) != 0) {
    DPRINTF("HDIOC_GETSECTORERROR failed\n");
    return -1;
  }

  return fileXioDevctl("hdd0:", HDIOC_GETERRORPARTNAME, NULL, 0, partitionName, APA_IDMAX);
}

char *runFsck(void) {
  char partitionName[APA_IDMAX] = {0};
  int res = checkHDD(partitionName);
  if (res == 0)
    return NULL;
  if (res != 1)
    return "Failed to check the hard drive for errors";

  msg("Filesystem needs checking: partition %s has errors\n", partitionName);

  char path[sizeof("fsck:hdd0:") + APA_IDMAX];
  snprintf(path, sizeof(path), "fsck:hdd0:%s", partitionName);
  iox_stat_t stat;
  if (fileXioGetStat(path + sizeof("fsck:") - 1, &stat) != 0 || stat.mode != APA_TYPE_PFS || (stat.attr & APA_FLAG_SUB)) {
    msg("Skipping repair: could not verify a main PFS volume\n");
    sleep(3);
    return NULL;
  }

  int moduleResult;
  res = SifExecModuleBuffer(fsck_irx, size_fsck_irx, 0, NULL, &moduleResult);
  if (res < 0 || moduleResult != 0)
    return "Failed to load the HDD repair module";

  // Open the path and start the check
  msg("Repairing the drive...\n");
  int fd = fileXioOpen(path, FIO_O_RDWR, FSCK_MODE_AUTO | FSCK_MODE_WRITE);
  res = fd;
  if (fd >= 0) {
    res = fileXioIoctl2(fd, FSCK_IOCTL2_CMD_START, NULL, 0, NULL, 0);
    if (res == 0)
      res = fileXioIoctl2(fd, FSCK_IOCTL2_CMD_WAIT, NULL, 0, NULL, 0);

    // WAIT only completes once fsck is finished. Close reports the repair result.
    int closeResult = fileXioClose(fd);
    if (res == 0 && closeResult < 0)
      res = closeResult;
  }

  if (initModules(Target_Default) != 0)
    return "Failed to reinitialize the hard drive after repair";
  if (res != 0) {
    DPRINTF("fsck failed: %d\n", res);
    return "Failed to complete HDD repair";
  }

  // Check if the flag was cleared
  if (fileXioDevctl("hdd0:", HDIOC_GETERRORPARTNAME, NULL, 0, partitionName, APA_IDMAX) != 0)
    return "HDD errors remain after repair";

  return NULL;
}

// Mounts the partition specified in path
int mountPFS(char *path) {
  // Extract partition path
  char *filePath = strstr(path, ":pfs:");
  char pathSeparator = '\0';
  if (filePath || (filePath = strchr(path, '/'))) {
    // Terminate the partition path
    pathSeparator = filePath[0];
    filePath[0] = '\0';
  }

  // Mount the partition
  int res = fileXioMount("pfs0:", path, FIO_MT_RDONLY);
  if (pathSeparator != '\0')
    filePath[0] = pathSeparator; // Restore the path
  if (res)
    return -ENODEV;

  return 0;
}

// Unmounts the currently mounted partition
int umountPFS() { return fileXioUmount("pfs0:"); }
