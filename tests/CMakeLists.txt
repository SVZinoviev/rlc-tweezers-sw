cmake_minimum_required(VERSION 3.22)
project(calibration_host_tests LANGUAGES C)
enable_testing()

add_executable(calibration_test
    calibration_test.c
    ../src/app/calibration.c
    ../src/drivers/calibration_flash.c
)
target_include_directories(calibration_test PRIVATE mocks ../src/app ../src/drivers)
target_compile_options(calibration_test PRIVATE -Wall -Wextra -Werror -UNDEBUG -fno-pie)
target_link_options(calibration_test PRIVATE -no-pie)
target_link_libraries(calibration_test PRIVATE m)
add_test(NAME calibration_workflow_and_flash COMMAND calibration_test)

add_executable(calibration_ui_test
    calibration_ui_test.c
    ../kaikki-framework/program-modules/fsm/fsm_base.c
)
target_include_directories(calibration_ui_test PRIVATE mocks ../src/app ../src/drivers
    ../kaikki-framework ../kaikki-framework/program-modules/lists)
target_compile_options(calibration_ui_test PRIVATE -Wall -Wextra -Wno-unused-parameter
    -ffunction-sections -fdata-sections -UNDEBUG)
target_link_options(calibration_ui_test PRIVATE -Wl,--gc-sections)
add_test(NAME calibration_encoder_menu COMMAND calibration_ui_test)

add_executable(adc_integrator_test adc_integrator_test.c)
target_include_directories(adc_integrator_test PRIVATE mocks ../src/app ../src/drivers ../src/system ../kaikki-framework)
target_compile_options(adc_integrator_test PRIVATE -Wall -Wextra -Werror -UNDEBUG -ffunction-sections -fdata-sections)
target_link_options(adc_integrator_test PRIVATE -Wl,--gc-sections)
target_link_libraries(adc_integrator_test PRIVATE m)
add_test(NAME adc_long_integration COMMAND adc_integrator_test)

add_executable(mux_console_test
    mux_console_test.c
    ../src/app/calibration.c
    ../kaikki-framework/program-modules/shell/commands_parser.c
)
target_include_directories(mux_console_test PRIVATE mocks ../src/app ../src/drivers
    ../kaikki-framework ../kaikki-framework/program-modules/lists)
target_compile_options(mux_console_test PRIVATE -Wall -Wextra -Wno-unused-parameter
    -ffunction-sections -fdata-sections -UNDEBUG)
target_link_options(mux_console_test PRIVATE -Wl,--gc-sections)
target_link_libraries(mux_console_test PRIVATE m)
add_test(NAME mux_console_noise_capture COMMAND mux_console_test)

add_executable(wave_generator_test
    wave_generator_test.c
    ../kaikki-framework/program-modules/kfw-math/sin-cos-lut/sin_cos_lut.c
)
target_include_directories(wave_generator_test PRIVATE mocks ../src/app ../src/drivers ../kaikki-framework)
target_compile_options(wave_generator_test PRIVATE -Wall -Wextra -Werror -UNDEBUG
    -ffunction-sections -fdata-sections)
target_link_options(wave_generator_test PRIVATE -Wl,--gc-sections)
add_test(NAME excitation_amplitude_range COMMAND wave_generator_test)

add_subdirectory(../kaikki-framework/program-modules/kfw-math/tests kfw-math-tests)
