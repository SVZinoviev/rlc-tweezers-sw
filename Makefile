######################################
# target
######################################
TARGET = rlc-tweezers-v2


######################################
# building variables
######################################
# debug build?
DEBUG = 1
# optimization
OPT = -Og


#######################################
# paths
#######################################
# Build path
BUILD_DIR = build
KFW_BUILD_DIR = kfw

BUILD_DIR_PATH = $(PWD)/$(BUILD_DIR)
KFW_BUILD_DIR_PATH = $(BUILD_DIR_PATH)/$(KFW_BUILD_DIR)

export BUILD_DIR_PATH
export KFW_BUILD_DIR_PATH

######################################
# source
######################################
# C sources
C_SOURCES +=  \
src/app/main.c \
src/app/pga.c \
src/app/measurement_adc.c \
src/app/wave_generator.c \
src/app/impedance_calc.c \
src/app/console.c \
src/app/measurement_thread.c \
src/app/display_fonts.c \
src/app/display_thread.c \
src/app/power_manager.c \
src/app/control_thread.c \
src/system/system_error.c \
src/system/system_clock.c \
src/system/system_stm32g4xx.c \
src/system/system_timebase_tim.c \
src/system/stm32g4xx_it.c \
src/drivers/adc.c \
src/drivers/tim.c \
src/drivers/dma.c \
src/drivers/dac.c \
src/drivers/spi.c \
src/drivers/gpio.c \
src/drivers/uart.c \
src/drivers/i2c.c \
src/drivers/ext_interrupts.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_cortex.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_tim.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_tim_ex.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_pwr.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_pwr_ex.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_gpio.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_adc.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_adc_ex.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_rcc.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_rcc_ex.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_dma.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_dac.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_dac_ex.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_spi.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_spi_ex.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_exti.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_uart.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_uart_ex.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_i2c.c \
src/mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_i2c_ex.c


# ASM sources
ASM_SOURCES =  \
src/mcu/startup_stm32g431xx.s


#######################################
# binaries
#######################################
PREFIX = arm-none-eabi-
# The gcc compiler bin path can be either defined in make command via GCC_PATH variable (> make GCC_PATH=xxx)
# either it can be added to the PATH environment variable.
ifdef GCC_PATH
CC = $(GCC_PATH)/$(PREFIX)gcc
AS = $(GCC_PATH)/$(PREFIX)gcc -x assembler-with-cpp
CP = $(GCC_PATH)/$(PREFIX)objcopy
SZ = $(GCC_PATH)/$(PREFIX)size
else
CC = $(PREFIX)gcc
AS = $(PREFIX)gcc -x assembler-with-cpp
CP = $(PREFIX)objcopy
SZ = $(PREFIX)size
endif
HEX = $(CP) -O ihex
BIN = $(CP) -O binary -S

export CC

#######################################
# CFLAGS
#######################################
# cpu
CPU = -mcpu=cortex-m4

# fpu
FPU = -mfpu=fpv4-sp-d16

# float-abi
FLOAT-ABI = -mfloat-abi=hard

# mcu
MCU = $(CPU) -mthumb $(FPU) $(FLOAT-ABI)

# macros for gcc
# AS defines
AS_DEFS = 

# C defines
C_DEFS =  \
-DUSE_HAL_DRIVER \
-DSTM32G431xx


# AS includes
AS_INCLUDES =  

# C includes
C_INCLUDES +=  \
-Isrc/app \
-Isrc/system \
-Isrc/drivers \
-Isrc/mcu \
-Isrc/os \
-Ikaikki-framework \
-Ikaikki-framework/free-rtos \
-Ikaikki-framework/free-rtos/FreeRTOS-Kernel/include \
-Ikaikki-framework/free-rtos/FreeRTOS-Kernel/portable/GCC/ARM_CM4F \
-Isrc/mcu/CMSIS/Include \
-Isrc/mcu/CMSIS/Device/ST/STM32G4xx/Include \
-Isrc/mcu/STM32G4xx_HAL_Driver/Inc \
-Isrc/mcu/STM32G4xx_HAL_Driver/Inc/Legacy

# MODULES RELATED
FREE_RTOS_PORT = ARM_CM4F
FREE_RTOS_CONFIG_PATH = $(PWD)/src/os
FREE_RTOS_HEAP_MODEL = heap_1
export FREE_RTOS_PORT
export FREE_RTOS_CONFIG_PATH
export FREE_RTOS_HEAP_MODEL

modules += \
kaikki-framework/program-modules/lists \
kaikki-framework/program-modules/soft-timers \
kaikki-framework/program-modules/logger \
kaikki-framework/ic-drivers/ads127l11 \
kaikki-framework/ic-drivers/adg714 \
kaikki-framework/free-rtos \
kaikki-framework/program-modules/ipc \
kaikki-framework/ic-drivers/ch1116 \
kaikki-framework/program-modules/shell \
kaikki-framework/program-modules/math/sin-cos-lut \
kaikki-framework/program-modules/fsm


# compile gcc flags
ASFLAGS = $(MCU) $(AS_DEFS) $(AS_INCLUDES) $(OPT) -Wall -fdata-sections -ffunction-sections

CFLAGS += $(MCU) $(C_DEFS) $(C_INCLUDES) $(OPT) -Wall -fdata-sections -ffunction-sections

ifeq ($(DEBUG), 1)
CFLAGS += -g -gdwarf-2
endif


# Generate dependency information

export CFLAGS

#######################################
# LDFLAGS
#######################################
# link script
LDSCRIPT = src/mcu/STM32G431CBUx_FLASH.ld

# libraries
LIBS = -lc -lm -lnosys
LIBDIR = 
LDFLAGS = $(MCU) -specs=nano.specs -T$(LDSCRIPT) $(LIBDIR) $(LIBS) -Wl,-Map=$(BUILD_DIR)/$(TARGET).map,--cref -Wl,--gc-sections -u _printf_float

# default action: build all
all: $(BUILD_DIR)/$(TARGET).elf $(BUILD_DIR)/$(TARGET).hex $(BUILD_DIR)/$(TARGET).bin


#######################################
# build the application
#######################################
# list of objects
OBJECTS += $(addprefix $(BUILD_DIR)/,$(notdir $(C_SOURCES:.c=.o)))
vpath %.c $(sort $(dir $(C_SOURCES)))
# list of ASM program objects
OBJECTS += $(addprefix $(BUILD_DIR)/,$(notdir $(ASM_SOURCES:.s=.o)))
vpath %.s $(sort $(dir $(ASM_SOURCES)))

$(BUILD_DIR)/%.o: %.c Makefile | $(BUILD_DIR)
	$(CC) -c $(CFLAGS) -MMD -MP -MF $(@:%.o=%.d) -Wa,-a,-ad,-alms=$(BUILD_DIR)/$(notdir $(<:.c=.lst)) $< -o $@

$(modules): $(KFW_BUILD_DIR)
	$(MAKE) --directory=$@

$(BUILD_DIR)/%.o: %.s Makefile | $(BUILD_DIR)
	$(AS) -c $(CFLAGS) -MMD -MP -MF $(@:%.o=%.d) $< -o $@

$(BUILD_DIR)/$(TARGET).elf: $(OBJECTS) Makefile $(modules) $(KFW_BUILD_DIR)
	$(CC) $(OBJECTS) $(wildcard build/kfw/*.o) $(LDFLAGS) -o $@
	$(SZ) $@

$(BUILD_DIR)/%.hex: $(BUILD_DIR)/%.elf | $(BUILD_DIR)
	$(HEX) $< $@
	
$(BUILD_DIR)/%.bin: $(BUILD_DIR)/%.elf | $(BUILD_DIR)
	$(BIN) $< $@	
	
$(KFW_BUILD_DIR): $(BUILD_DIR)
	mkdir -p $(BUILD_DIR)/$@

$(BUILD_DIR):
	mkdir $@	

#######################################
# clean up
#######################################
clean:
	-rm -fR $(BUILD_DIR)
  
tests:
	$(MAKE) --directory=kaikki-framework/tests
#######################################
# dependencies
#######################################
-include $(wildcard $(BUILD_DIR)/*.d)
