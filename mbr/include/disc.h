#ifndef _DISC_H_
#define _DISC_H_

// Starts PS1/PS2 game CD/DVD
int startGameDisc();

// Boots PS2 disc directly or via PS2LOGO
void handlePS2Disc(char *bootPath, char *eGSMArgument);

// Starts the DVD Player from a custom path, memory card update or ROM
void handleDVDVideo(int skipInit);

// Executes the sceCdAutoAdjustCtrl call
void cdAutoAdjust(int mode);

// Updates MechaCon NVRAM config with selected PS1DRV options, screen type and language.
// Applies kernel patches and sets the OSD configuration
void initializeOSDConfig();

#endif
