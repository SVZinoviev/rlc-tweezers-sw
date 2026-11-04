set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(GCC_PATH "" CACHE PATH "Directory containing the Arm GNU toolchain binaries")
find_program(CMAKE_C_COMPILER arm-none-eabi-gcc HINTS "${GCC_PATH}" REQUIRED)
find_program(CMAKE_CXX_COMPILER arm-none-eabi-g++ HINTS "${GCC_PATH}" REQUIRED)
set(CMAKE_ASM_COMPILER "${CMAKE_C_COMPILER}")
get_filename_component(ARM_TOOLCHAIN_BIN "${CMAKE_C_COMPILER}" DIRECTORY)
find_program(CMAKE_OBJCOPY arm-none-eabi-objcopy
    HINTS "${GCC_PATH}" "${ARM_TOOLCHAIN_BIN}" REQUIRED)
find_program(CMAKE_SIZE arm-none-eabi-size
    HINTS "${GCC_PATH}" "${ARM_TOOLCHAIN_BIN}" REQUIRED)

# All targets, including the FreeRTOS libraries, must use the same ABI.
set(ARM_CPU_FLAGS "-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard")
set(CMAKE_C_FLAGS_INIT "${ARM_CPU_FLAGS}")
set(CMAKE_CXX_FLAGS_INIT "${ARM_CPU_FLAGS}")
set(CMAKE_ASM_FLAGS_INIT "${ARM_CPU_FLAGS} -x assembler-with-cpp")
