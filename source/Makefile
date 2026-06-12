# BE-U1000 SDK Demo
SDK_DIR = $(realpath $(CURDIR)/..)
BOARD = EVU_BA_2_5

# Only build portable files (exclude ARM-specific sources)
SRC_AUTOSEARCH = 0

# Project source directories
SRC_DIR += $(CURDIR)/hal/main/c
SRC_DIR += $(CURDIR)/hal/debug/c
SRC_DIR += $(CURDIR)/hal/kernal/c
SRC_DIR += $(CURDIR)/hal/toolbox/c
SRC_DIR += $(CURDIR)/hal/driver/c
SRC_DIR += $(CURDIR)/dal/c
SRC_DIR += $(CURDIR)/app/c
SRC_DIR += $(CURDIR)   # syscalls.c

# Exclude ARM-specific files (will be replaced by BE-U1000 versions)

# Additional HAL drivers not in bsp.mk
CSRC += $(SDK_DIR)/Drivers/HAL/Src/bmcu_dma.c

# Include the main makefile
include $(SDK_DIR)/Tools/build/common.mk

# Project header directories (must be after common.mk include)
INC_DIR += $(CURDIR)/hal/main/h
INC_DIR += $(CURDIR)/hal/debug/h
INC_DIR += $(CURDIR)/hal/kernal/h
INC_DIR += $(CURDIR)/hal/toolbox/h
INC_DIR += $(CURDIR)/hal/driver/h

# Rebuild INCLUDES with updated INC_DIR
INCLUDES := $(addprefix -I,$(INC_DIR))

# Flash firmware via DFU
flash: bin
	@echo "Flashing $(TARGET).bin ..."
	dfu-util -d cafe:2303 -a 2 -D $(TARGET).bin
