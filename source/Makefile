# BE-U1000 SDK Demo
SDK_DIR = $(realpath $(CURDIR)/..)
BOARD = EVU_BA_2_5

# Only build portable files (exclude ARM-specific sources)
SRC_AUTOSEARCH = 0

# Project source directories
SRC_DIR += $(CURDIR)/hal/main/c
CSRC_EXCLUDE += $(CURDIR)/hal/main/c/test_main.c
SRC_DIR += $(CURDIR)/hal/debug/c
SRC_DIR += $(CURDIR)/hal/kernal/c
SRC_DIR += $(CURDIR)/hal/toolbox/c
SRC_DIR += $(CURDIR)/hal/driver/c
#CSRC_EXCLUDE += $(CURDIR)/hal/driver/c/BE_can_drv.c
#CSRC_EXCLUDE += $(CURDIR)/hal/driver/c/BE_can_reg.c
SRC_DIR += $(CURDIR)/dal/c
# MMI: Compile for YX_MMI_DirSend test
CSRC += $(CURDIR)/app/mmi/c/yx_mmi_com.c
CSRC += $(CURDIR)/app/mmi/c/yx_mmi_send.c
CSRC += $(CURDIR)/app/mmi/c/yx_mmi_recv.c
CSRC += $(CURDIR)/app/mmi/c/yx_mmi_extprotocol.c
SRC_DIR += $(CURDIR)   # syscalls.c

# APP layer RISC-V stubs (exclude ARM originals in app/common/c)
CSRC += $(CURDIR)/app/common/c/yx_app_tsk.c

# UART DMA loopback stress test
CSRC += $(CURDIR)/app/stub/yx_app_stress_test.c

# MMI send test
CSRC += $(CURDIR)/app/stub/yx_app_mmi_test.c

# CAN driver test stub
CSRC += $(CURDIR)/app/stub/yx_app_can_test_stub.c

# CAN driver test cases
SRC_DIR += $(CURDIR)/hal/driver/test
CSRC_EXCLUDE += $(CURDIR)/hal/driver/test/BE_can_test_main.c

# CANFD HAL driver (required by BE_can_drv)
CSRC += $(SDK_DIR)/Drivers/HAL/Src/bmcu_canfd.c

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
INC_DIR += $(CURDIR)/hal/driver/test
INC_DIR += $(CURDIR)/dal/h
INC_DIR += $(CURDIR)/app/include
INC_DIR += $(CURDIR)/app/common/h
INC_DIR += $(CURDIR)/app/mmi/h
# Rebuild INCLUDES with updated INC_DIR
INCLUDES := $(addprefix -I,$(INC_DIR))

# Flash firmware via DFU
flash: bin
	@echo "Flashing $(TARGET).bin ..."
	dfu-util -d cafe:2303 -a 2 -D $(TARGET).bin
