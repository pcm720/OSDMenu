#ifndef _DVDVIDEO_H_
#define _DVDVIDEO_H_

// Finds the region-specific DVD Player update on either memory card
char *findDVDPlayerUpdate();

// Starts the built-in DVD Player
int bootROMDVDPlayer();

// Checks if the inserted DVD Video disc is an ESR-patched disc
int checkESR();

#endif
