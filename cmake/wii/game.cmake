# Wii build, configured with devkitPro's toolchain file:
#   cmake -B build-wii -DCMAKE_TOOLCHAIN_FILE=C:/devkitPro/cmake/Wii.cmake
# Entry point and SDL shim: platform/wii. Hardware backend: third_party/psyz/psyz/src/wii.

if(PE_MODS OR BUILD_TESTING)
    message(FATAL_ERROR "PE_MODS and BUILD_TESTING are desktop-only")
endif()

# PsyZ and the game take SDL's include path from this target. Defining it first
# keeps PsyZ from adding SDL itself.
add_library(pe-wii-sdl INTERFACE)
target_include_directories(pe-wii-sdl INTERFACE "${CMAKE_SOURCE_DIR}/platform/wii/include")
add_library(SDL3::SDL3 ALIAS pe-wii-sdl)

function(pe_wii_configure_executable target)
    set_target_properties(${target} PROPERTIES OUTPUT_NAME parasite-eve-wii SUFFIX ".elf")
    target_link_options(${target} PRIVATE "-Wl,-Map,${CMAKE_BINARY_DIR}/parasite-eve-wii.map")
    target_link_libraries(${target} PRIVATE "${CMAKE_SOURCE_DIR}/platform/wii/limits.ld")
    ogc_create_dol(${target})
endfunction()

set(CMAKE_DL_LIBS "")      # no dynamic loader on the console
