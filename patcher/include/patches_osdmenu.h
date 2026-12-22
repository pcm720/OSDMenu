#ifndef _PATCHES_OSDMENU_H_
#define _PATCHES_OSDMENU_H_
// OSDMenu patches
#include "gs.h"
#include <stdint.h>

// Extends version menu with custom entries
void patchVersionInfo(uint8_t *osd);

// Overrides SetGsCrt and sceGsPutDispEnv functions to support 480p and 1080i output modes
// ALWAYS call restoreGSVideoMode before launching apps
void patchGSVideoMode(uint8_t *osd, GSVideoMode outputMode);

// Restores SetGsCrt.
// Can be safely called even if GS video mode patch wasn't applied
void restoreGSVideoMode();

// Browser application launch patch
void patchBrowserApplicationLaunch(uint8_t *osd, int isProtokernel);

// Sets kernel PS1DRV configuration to values set in OSDMENU.CNF if not initialized
void patchPS1DRVConfig(uint8_t *osd);

// Patches OSD region
void patchOSDRegion(uint8_t *osd);

// Patches OSD disc launch handling in intro and clock handlers to not enter
// Browser or launch disc when the disc is inserted
void patchOSDAutoDiscHandling(uint8_t *osd);

#ifndef HOSD
// Patches out the sceCdForbidDVDP call that prevents DVD game discs from working
// on a cold boot unless the tray is cycled.
void patchOSDForbidDVDP(uint8_t *osd);

// Protokernel patches

// Extends version menu with custom entries
void patchVersionInfoProtokernel(uint8_t *osd);

// Overrides SetGsCrt and sceGsPutDispEnv functions to support 480p and 1080i output modes
void patchGSVideoModeProtokernel(uint8_t *osd, GSVideoMode outputMode);

// Sets kernel PS1DRV configuration to values set in OSDMENU.CNF if not initialized
void patchPS1DRVConfigProtokernel();
#else
// HDD-OSD patches

// Homebrew atad driver with LBA48 support
extern unsigned char legacy_ps2atad_irx[] __attribute__((aligned(16)));
extern uint32_t size_legacy_ps2atad_irx;

// Used for relocating the legacy ps2atad module during HDD-OSD decompression
extern uint8_t *legacy_ps2atad_irx_addr;

// Patches newer IOP modules into HDD-OSD
void patchHOSDModules();

// Adds support for hiding partitions that have the '.HIDDEN' suffix
void patchBrowserHiddenPartitions();
#endif

#endif
