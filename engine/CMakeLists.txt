# The Zwerven engine. Plain C++17, no JUCE, no plugin code.
#
# fw/ holds Zwerven's copies of the firmware files (marbles random and ramp code, the stmlib parts they use), with
# their MIT notices, renamed (zwmarbles, zwstmlib) so the tests can compile them next to the unchanged originals.

add_library(zwerven_engine STATIC
    src/Machine.cpp
    src/Engine.cpp
    src/Scales.cpp
    src/CcStream.cpp
    fw/zw/marbles/random/t_generator.cc
    fw/zw/marbles/random/x_y_generator.cc
    fw/zw/marbles/random/output_channel.cc
    fw/zw/marbles/random/lag_processor.cc
    fw/zw/marbles/random/quantizer.cc
    fw/zw/marbles/random/discrete_distribution_quantizer.cc
    fw/zw/marbles/ramp/ramp_extractor.cc
    fw/zw/marbles/resources.cc
    fw/zw/stmlib/dsp/units.cc
)

target_include_directories(zwerven_engine PUBLIC include)
target_include_directories(zwerven_engine SYSTEM PUBLIC fw)     # the firmware copies: no warnings from them in the plugin
target_compile_definitions(zwerven_engine PUBLIC TEST)     # stmlib: portable C++ instead of ARM instructions
target_compile_features(zwerven_engine PUBLIC cxx_std_17)
if(NOT MSVC)
    # No fast-math: the engine must compute exactly what the firmware's code computes.
    target_compile_options(zwerven_engine PRIVATE -fno-fast-math -ffp-contract=off)
endif()

if(ZWERVEN_BUILD_TESTS)
    add_executable(zwerven_engine_test tests/engine_test.cpp)
    target_link_libraries(zwerven_engine_test PRIVATE zwerven_engine)
    target_compile_options(zwerven_engine_test PRIVATE -ffp-contract=off)
    add_test(NAME engine COMMAND zwerven_engine_test)

    # Writes the engine's real MIDI stream; the mapper test (Node.js) feeds it through the Scripter mapper.
    add_executable(zwerven_ccdump tests/ccdump.cpp)
    target_link_libraries(zwerven_ccdump PRIVATE zwerven_engine)
    find_program(NODE_EXE node)
    if(NODE_EXE)
        add_test(NAME mapper
                 COMMAND ${CMAKE_COMMAND} -E env ZWERVEN_CCDUMP=$<TARGET_FILE:zwerven_ccdump>
                         ${NODE_EXE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/mapper_test.js
                         ${CMAKE_CURRENT_SOURCE_DIR}/../tools/mapper/Zwerven-Mapper.js
                         ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures)
    else()
        message(FATAL_ERROR "Node.js is needed for the mapper test")
    endif()

    # The 0.1.0 engine as shipped, frozen under its own names, run next to this one: old sounds must not change.
    set(FROZEN tests/frozen-0.1.0)
    add_executable(zwerven_unchanged_test
        tests/unchanged_test.cpp
        ${FROZEN}/Machine.cpp ${FROZEN}/Engine.cpp ${FROZEN}/Scales.cpp ${FROZEN}/CcStream.cpp
        ${FROZEN}/zw010/marbles/random/t_generator.cc
        ${FROZEN}/zw010/marbles/random/x_y_generator.cc
        ${FROZEN}/zw010/marbles/random/output_channel.cc
        ${FROZEN}/zw010/marbles/random/lag_processor.cc
        ${FROZEN}/zw010/marbles/random/quantizer.cc
        ${FROZEN}/zw010/marbles/random/discrete_distribution_quantizer.cc
        ${FROZEN}/zw010/marbles/ramp/ramp_extractor.cc
        ${FROZEN}/zw010/marbles/resources.cc
        ${FROZEN}/zw010/stmlib/dsp/units.cc)
    target_include_directories(zwerven_unchanged_test SYSTEM PRIVATE ${FROZEN})
    target_link_libraries(zwerven_unchanged_test PRIVATE zwerven_engine)
    target_compile_options(zwerven_unchanged_test PRIVATE -w -fno-fast-math -ffp-contract=off)
    add_test(NAME unchanged COMMAND zwerven_unchanged_test)

    # The UNCHANGED firmware files, compiled next to the engine and run side by side with it.
    add_executable(zwerven_firmware_test
        tests/firmware_test.cpp
        tests/firmware/marbles/random/t_generator.cc
        tests/firmware/marbles/random/x_y_generator.cc
        tests/firmware/marbles/random/output_channel.cc
        tests/firmware/marbles/random/lag_processor.cc
        tests/firmware/marbles/random/quantizer.cc
        tests/firmware/marbles/random/discrete_distribution_quantizer.cc
        tests/firmware/marbles/ramp/ramp_extractor.cc
        tests/firmware/marbles/resources.cc
        tests/firmware/stmlib/dsp/units.cc)
    target_include_directories(zwerven_firmware_test PRIVATE tests/firmware)
    target_link_libraries(zwerven_firmware_test PRIVATE zwerven_engine)
    target_compile_options(zwerven_firmware_test PRIVATE -w -fno-fast-math -ffp-contract=off)
    add_test(NAME firmware COMMAND zwerven_firmware_test)

    # The same, with the clock follower replaced by a stand-in that hands over the song-position ramp (Sync).
    add_executable(zwerven_firmware_sync_test
        tests/firmware_test.cpp
        tests/firmware/marbles/random/t_generator.cc
        tests/firmware/marbles/random/x_y_generator.cc
        tests/firmware/marbles/random/output_channel.cc
        tests/firmware/marbles/random/lag_processor.cc
        tests/firmware/marbles/random/quantizer.cc
        tests/firmware/marbles/random/discrete_distribution_quantizer.cc
        tests/firmware/marbles/resources.cc
        tests/firmware/stmlib/dsp/units.cc)
    target_include_directories(zwerven_firmware_sync_test BEFORE PRIVATE tests/stub_sync)
    target_include_directories(zwerven_firmware_sync_test PRIVATE tests/firmware)
    target_compile_definitions(zwerven_firmware_sync_test PRIVATE ZWERVEN_STUB_SYNC)
    target_link_libraries(zwerven_firmware_sync_test PRIVATE zwerven_engine)
    target_compile_options(zwerven_firmware_sync_test PRIVATE -w -fno-fast-math -ffp-contract=off)
    add_test(NAME firmware_sync COMMAND zwerven_firmware_sync_test)
endif()
