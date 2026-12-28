IOP_BIN_DIR ?= irx/
IOP_BIN = $(IOP_BIN_DIR)fsck.irx
IOP_SRC_DIR = src/
IOP_INC_DIR = src/
IOP_OBJS = fsck.o misc_fsck.o bitmap_fsck.o imports.o bitmap.o block.o cache.o inode.o journal.o misc.o super.o

IOP_CFLAGS += -DIOMANX_OLD_NAME_COMPATIBILITY=0 -DIOMANX_OLD_NAME_ADDDELDRV=0 -DPFS_OSD_VER
IOP_INCS += -Ilibpfs/include
IOP_LIBS += -lgcc

.PHONY: all clean
all: $(IOP_BIN)

clean:
	rm -f -r $(IOP_BIN_DIR) $(IOP_OBJS_DIR)

include $(PS2SDK)/Defs.make
include $(PS2SDK)/samples/Makefile.iopglobal

$(IOP_OBJS_DIR)%.o: libpfs/src/%.c
	$(DIR_GUARD)
	$(IOP_C_COMPILE) -c $< -o $@

$(IOP_OBJS): $(wildcard src/*.h libpfs/include/*.h) Makefile
