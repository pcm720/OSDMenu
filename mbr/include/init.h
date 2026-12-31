#ifndef _INIT_H_
#define _INIT_H_

typedef enum {
  Target_Default,
  Target_HDD,
  Target_XFROM,
} TargetDevice;

// Loads IOP modules
int initModules(TargetDevice device);

// Loads the DVRP drivers and rmmanx for XFROMBOOT PSX remote handling
int loadRemoteModules(void);

// Disables the Macrovision protection by installing a resident kernel-mode hook
// that pre-patches arguments to SetGsHParam
void installPSXVideoFix(void);

#endif
