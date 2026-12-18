# ##############################################################################
# CMakeLists.txt — cCircularBufferDriver
#
# Builds the circular buffer driver library (cCircularBufferDriver) as either a
# static or shared library depending on the COMPILE_CIRCULAR_BUFFER_DRIVER_LIBRARY_STATIC
# flag set by the parent CMakeLists.txt.
#
# Library layout:
#   source/       — private implementation (.c files compiled into the library)
#   include/      — private headers (only visible inside this library)
#   publicInclude/— public API headers (propagated to all consumers via PUBLIC)
#
# Dependencies:
#   commonMacros  — header-only INTERFACE target providing shared project macros
#   commonTypes   — header-only INTERFACE target providing shared project types.
#
# Version header:
#   cCircularBufferDriverVersion.h is auto-generated into the build tree on every
#   cmake --build invocation via generateVersion.cmake. It is written to:
#     <publicInclude>/generated/cCircularBufferDriverVersion.h
#   and exposes CIRCULAR_BUFFER_DRIVER_VERSION_MAJOR/MINOR/PATCH/BUILD_TYPE/STRING.
#   A stub is written at configure time so the file exists for dep scanning.
#
# Unit tests:
#   Conditionally compiled when UNIT_TESTS is ON and the test source file
#   unittest/cCircularBufferDriver_test.cpp exists. Linked against GTest::gtest_main
#   and discovered automatically via gtest_discover_tests().
# ##############################################################################

# --- Version header setup -----------------------------------------------------
set(VERSION_HEADER_DIR  ${CMAKE_CURRENT_SOURCE_DIR}/publicInclude/generated)
set(VERSION_HEADER_FILE ${VERSION_HEADER_DIR}/cCircularBufferDriverVersion.h)

if( COMPILE_CIRCULAR_BUFFER_DRIVER_LIBRARY_STATIC )
    set(CIRCULAR_BUFFER_DRIVER_BUILD_TYPE "STATIC")
    set(CIRCULAR_BUFFER_DRIVER_BUILD_TYPE_ENUM STATIC_LIBRARY_BUILD)
else()
    set(CIRCULAR_BUFFER_DRIVER_BUILD_TYPE "DYNAMIC")
    set(CIRCULAR_BUFFER_DRIVER_BUILD_TYPE_ENUM DYNAMIC_LIBRARY_BUILD)
endif()

# Write a stub at configure time so the path exists and dependency scanning works
# before the real file is generated on the first build.
file(MAKE_DIRECTORY ${VERSION_HEADER_DIR})
if(NOT EXISTS ${VERSION_HEADER_FILE})
    file(WRITE ${VERSION_HEADER_FILE}
        "/* Stub — replaced at build time by generateVersion.cmake */\n"
        "#ifndef C_CIRCULAR_BUFFER_DRIVER_VERSION_H\n"
        "#define C_CIRCULAR_BUFFER_DRIVER_VERSION_H\n"
        "#endif /* C_CIRCULAR_BUFFER_DRIVER_VERSION_H */\n"
    )
endif()
# ------------------------------------------------------------------------------


if( COMPILE_CIRCULAR_BUFFER_DRIVER_LIBRARY_STATIC )
    add_library(${CIRCULAR_BUFFER_DRIVER_LIBRARY_NAME} STATIC
        source/cCircularBufferDriver.c
        source/cCircularBufferGet.c
        source/cCircularBufferPush.c
        source/cCircularBufferReset.c
        source/cCircularBufferInit.c
    )
else()
    add_library(${CIRCULAR_BUFFER_DRIVER_LIBRARY_NAME} SHARED
        source/*.c
    )
endif()

target_include_directories(${CIRCULAR_BUFFER_DRIVER_LIBRARY_NAME}
    PRIVATE
        include
    PUBLIC
        publicInclude
)

target_link_libraries(${CIRCULAR_BUFFER_DRIVER_LIBRARY_NAME}
    PUBLIC
        cCommonMacros
        cCommonTypes        
)

if ( USE_MUTEXES )
    target_link_libraries(${CIRCULAR_BUFFER_DRIVER_LIBRARY_NAME}
        PUBLIC
            cMutexDriver
    )
endif()

# Propagate UNIT_TESTS as a compile definition (PUBLIC so it also reaches anything
# that links this library, e.g. cCircularBufferDriverTest below) so the test-only
# reset hook (resetCircularBufferDriverForTest) compiles in. It is absent whenever
# UNIT_TESTS is OFF, so it never ships in a release build.
if( UNIT_TESTS )
    target_compile_definitions(${CIRCULAR_BUFFER_DRIVER_LIBRARY_NAME}
        PUBLIC
            UNIT_TESTS
    )
endif()

# Expose the generated header directory so consumers can #include it
target_include_directories(${CIRCULAR_BUFFER_DRIVER_LIBRARY_NAME}
    PUBLIC
        ${VERSION_HEADER_DIR}
)

# Always regenerate cCircularBufferDriverVersion.h at every build invocation.
# add_custom_target runs unconditionally (no output tracking), ensuring a
# fresh timestamp in PATCH on every cmake --build call.
add_custom_target(GenerateCircularBufferDriverVersion ALL
    COMMAND ${CMAKE_COMMAND}
        -DVERSION_MAJOR=${PROJECT_VERSION_MAJOR}
        -DVERSION_MINOR=${PROJECT_VERSION_MINOR}
        -DVERSION_PATCH=${PROJECT_VERSION_PATCH}
        -DVERSION_BUILD_TYPE=${CIRCULAR_BUFFER_DRIVER_BUILD_TYPE}
        -DVERSION_BUILD_TYPE_ENUM=${CIRCULAR_BUFFER_DRIVER_BUILD_TYPE_ENUM}
        -DOUTPUT_FILE=${VERSION_HEADER_FILE}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/generateVersion.cmake
    COMMENT "Regenerating cCircularBufferDriverVersion.h"
    VERBATIM
)

# Ensure the header exists before the library sources are compiled
add_dependencies(${CIRCULAR_BUFFER_DRIVER_LIBRARY_NAME} GenerateCircularBufferDriverVersion)


if( UNIT_TESTS AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/unittest/cCircularBufferDriver_test.cpp )
    add_executable(
        cCircularBufferDriverTest
        unittest/cCircularBufferDriver_test.cpp
    )

    target_include_directories(cCircularBufferDriverTest
        PRIVATE
            include
        ../../cCommonMacros/include
        ../../cCommonTypes/include
    )

if ( USE_MUTEXES )
    target_include_directories(cCircularBufferDriverTest
        PRIVATE
            ../../cMutexDriver/cMutexDriverLib/publicInclude
    )
endif()

    target_link_libraries(
        cCircularBufferDriverTest
        ${CIRCULAR_BUFFER_DRIVER_LIBRARY_NAME}
        GTest::gtest_main
    )

    include(GoogleTest)
    gtest_discover_tests(cCircularBufferDriverTest)

    # --- Same tests with CIRCULAR_BUFFER_ALLOW_ISR_CALLS on -------------------
    # The build above leaves ISR calls off, so only the "rejected" path is
    # tested there. These two build extra copies of the driver with ISR calls
    # allowed, one for each way the mutex driver can be set up:
    #   IsrTryLock -- mutex driver built with MUTEX_ALLOW_TRY_LOCK_FROM_ISR on,
    #                 so an ISR try-locks and gets CIRCULAR_BUFFER_BUSY if held.
    #   IsrSkip    -- the normal mutex driver (try-lock from ISR off), so an
    #                 ISR skips the mutexes.
    # Interrupt context comes from the IRQ tracker in cMutexDriver, so these
    # only make sense with mutexes on.
    if( USE_MUTEXES )
        set(CB_TEST_SOURCES
            source/cCircularBufferDriver.c
            source/cCircularBufferGet.c
            source/cCircularBufferPush.c
            source/cCircularBufferReset.c
            source/cCircularBufferInit.c
        )
        set(CB_MUTEX_LIB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../cMutexDriver/cMutexDriverLib)

        # Mutex driver that lets mutexTryLock() run from an ISR.
        add_library(cMutexDriverIsrTryLock STATIC
            ${CB_MUTEX_LIB_DIR}/source/cMutexDriver.c
        )
        target_include_directories(cMutexDriverIsrTryLock
            PRIVATE
                ${CB_MUTEX_LIB_DIR}/include
            PUBLIC
                ${CB_MUTEX_LIB_DIR}/publicInclude
                ${CB_MUTEX_LIB_DIR}/publicInclude/generated
        )
        target_link_libraries(cMutexDriverIsrTryLock PUBLIC cCommonMacros cCommonTypes)
        target_compile_features(cMutexDriverIsrTryLock PUBLIC c_std_11)
        target_compile_definitions(cMutexDriverIsrTryLock
            PUBLIC
                UNIT_TESTS
                MUTEX_ALLOW_TRY_LOCK_FROM_ISR=DEF_TRUE
        )
        add_dependencies(cMutexDriverIsrTryLock GenerateMutexDriverVersion)

        function(add_circular_buffer_isr_test_variant VARIANT MUTEX_LIBRARY)
            add_library(cCircularBufferDriver${VARIANT} STATIC ${CB_TEST_SOURCES})
            target_include_directories(cCircularBufferDriver${VARIANT}
                PRIVATE
                    include
                PUBLIC
                    publicInclude
                    ${VERSION_HEADER_DIR}
            )
            target_link_libraries(cCircularBufferDriver${VARIANT}
                PUBLIC
                    cCommonMacros
                    cCommonTypes
                    ${MUTEX_LIBRARY}
            )
            target_compile_definitions(cCircularBufferDriver${VARIANT}
                PUBLIC
                    UNIT_TESTS
                    CIRCULAR_BUFFER_ALLOW_ISR_CALLS=DEF_TRUE
            )
            add_dependencies(cCircularBufferDriver${VARIANT} GenerateCircularBufferDriverVersion)

            add_executable(cCircularBufferDriver${VARIANT}Test
                unittest/cCircularBufferDriver_test.cpp
            )
            target_include_directories(cCircularBufferDriver${VARIANT}Test
                PRIVATE
                    include
            )
            target_link_libraries(cCircularBufferDriver${VARIANT}Test
                cCircularBufferDriver${VARIANT}
                GTest::gtest_main
            )
            gtest_discover_tests(cCircularBufferDriver${VARIANT}Test)
        endfunction()

        add_circular_buffer_isr_test_variant(IsrTryLock cMutexDriverIsrTryLock)
        add_circular_buffer_isr_test_variant(IsrSkip cMutexDriver)
    endif()
endif()
