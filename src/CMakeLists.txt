cmake_minimum_required(VERSION 3.22)

# Use the bare-metal Arm toolchain unless the caller supplies another one.
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/cmake/arm-none-eabi.cmake"
        CACHE FILEPATH "Toolchain file")
endif()

project(rlc-tweezers-v2 LANGUAGES C ASM)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_compile_options(
    -Wall
    -fdata-sections
    -ffunction-sections
    $<$<CONFIG:Debug>:-Og>
    $<$<CONFIG:Debug>:-gdwarf-2>
)

add_executable(${PROJECT_NAME}
    app/main.c
    app/pga.c
    app/measurement_adc.c
    app/wave_generator.c
    app/impedance_calc.c
    app/calibration.c
    app/calibration_storage.c
    app/console.c
    app/measurement_thread.c
    app/display_fonts.c
    app/display_thread.c
    app/power_manager.c
    app/control_thread.c
    system/system_error.c
    system/system_clock.c
    system/system_stm32g4xx.c
    system/system_timebase_tim.c
    system/stm32g4xx_it.c
    drivers/adc.c
    drivers/calibration_flash.c
    drivers/tim.c
    drivers/dma.c
    drivers/dac.c
    drivers/spi.c
    drivers/gpio.c
    drivers/uart.c
    drivers/i2c.c
    drivers/ext_interrupts.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_flash.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_flash_ex.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_cortex.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_tim.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_tim_ex.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_pwr.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_pwr_ex.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_gpio.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_adc.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_adc_ex.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_dma.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_dac.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_dac_ex.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_rcc.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_rcc_ex.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_exti.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_spi.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_uart.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_uart_ex.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_i2c.c
    mcu/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_i2c_ex.c
    mcu/startup_stm32g431xx.s
)
set_target_properties(${PROJECT_NAME} PROPERTIES SUFFIX ".elf")

target_compile_definitions(${PROJECT_NAME} PRIVATE USE_HAL_DRIVER STM32G431xx)
target_include_directories(${PROJECT_NAME} PRIVATE
    app
    system
    drivers
    mcu
    os
    mcu/CMSIS/Include
    mcu/CMSIS/Core/Include
    mcu/CMSIS/Device/ST/STM32G4xx/Include
    mcu/STM32G4xx_HAL_Driver/Inc
    mcu/STM32G4xx_HAL_Driver/Inc/Legacy
    ../kaikki-framework
)

# The framework attaches its components to the top-level project target.
set(FREERTOS_CONFIG_PATH "${CMAKE_CURRENT_SOURCE_DIR}/os")
set(FREERTOS_PORT GCC_ARM_CM4F CACHE STRING "FreeRTOS port")
set(FREERTOS_HEAP 1 CACHE STRING "FreeRTOS heap implementation")
add_subdirectory(../kaikki-framework kaikki-framework)
add_subdirectory(../kaikki-framework/ic-drivers/ads127l11 kaikki-framework/ic-drivers/ads127l11)
add_subdirectory(../kaikki-framework/ic-drivers/adg714 kaikki-framework/ic-drivers/adg714)
add_subdirectory(../kaikki-framework/ic-drivers/ch1116 kaikki-framework/ic-drivers/ch1116)

set(LINKER_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/mcu/STM32G431CBUx_FLASH.ld")
set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY LINK_DEPENDS "${LINKER_SCRIPT}")
target_link_options(${PROJECT_NAME} PRIVATE
    --specs=nano.specs
    "-T${LINKER_SCRIPT}"
    "-Wl,-Map=$<TARGET_FILE_DIR:${PROJECT_NAME}>/${PROJECT_NAME}.map,--cref"
    -Wl,--gc-sections
    -u _printf_float
)
target_link_libraries(${PROJECT_NAME} PRIVATE freertos_kernel c m nosys)

add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND "${CMAKE_OBJCOPY}" -O ihex "$<TARGET_FILE:${PROJECT_NAME}>"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/${PROJECT_NAME}.hex"
    COMMAND "${CMAKE_OBJCOPY}" -O binary -S "$<TARGET_FILE:${PROJECT_NAME}>"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/${PROJECT_NAME}.bin"
    COMMAND "${CMAKE_SIZE}" "$<TARGET_FILE:${PROJECT_NAME}>"
    BYPRODUCTS
        "${PROJECT_NAME}.hex"
        "${PROJECT_NAME}.bin"
    COMMENT "Generating HEX and BIN firmware images"
    VERBATIM
)
set_property(DIRECTORY APPEND PROPERTY ADDITIONAL_CLEAN_FILES "${PROJECT_NAME}.map")
