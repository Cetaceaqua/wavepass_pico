# This is the standard Pico SDK import shim. PICO_SDK_PATH may be exported by
# the WSL build environment or supplied as a CMake cache variable.
if (NOT PICO_SDK_PATH)
    if (DEFINED ENV{PICO_SDK_PATH})
        set(PICO_SDK_PATH $ENV{PICO_SDK_PATH})
    else()
        message(FATAL_ERROR "PICO_SDK_PATH is not set")
    endif()
endif()
include(${PICO_SDK_PATH}/external/pico_sdk_import.cmake)
