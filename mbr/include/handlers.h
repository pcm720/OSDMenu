#ifndef _HANDLERS_H_
#define _HANDLERS_H_

// Handles arguments supported by the HDD-OSD/PSBBN MBR
int handleOSDArgs(int argc, char *argv[]);

// Starts the executable pointed to by argv[0]
int handleConfigPath(int argc, char *argv[]);

// Starts the dnasload applcation
void handleDNAS(int argc, char *argv[]);

// Starts HDD application using data from the partition attribute area header
// Assumes argv[0] is the partition path
int handleHDDApplication(int argc, char *argv[]);

// Starts the executable pointed to by argv[0]
// Supports the following paths:
// $HOSDSYS — will run HOSDMenu or HDD-OSD. Make sure argv has space for the additional -mbrboot argument.
// $PSBBN — will run PSBBN without encrypting the arguments
// $XOSD — will run xosdmain.elf
// hdd?:<partition path>:PATINFO — will boot from HDD partition attribute area
// hdd?:<partition path>:pfs:<PFS path> — ELF from the HDD
// ata?:<partition path>:pfs:<PFS path> — ELF from the exFAT
// mc?: — ELF from the memory card
// xfrom: — ELF from the XFROM
// cdrom — CD/DVD
// dvd — DVD Player or ESR disc
int handlePath(int argc, char *argv[], int skipPSXSwitch);

#endif
