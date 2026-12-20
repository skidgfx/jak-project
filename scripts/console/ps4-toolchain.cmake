# CMake toolchain for the PS4 homebrew build of the game runtime.
#
# Wraps ps4-kit's toolchain (https://github.com/iHaiDeeZ/ps4-kit: clang 21 + libc++ 21 over the
# OpenOrbis C runtime) and reports the target as FreeBSD instead of "Generic", so that SDL and the
# other third-party CMake projects take their UNIX code paths.
#
#   cmake -B build-ps4 -G Ninja -DSTATICALLY_LINK=ON \
#         -DCMAKE_TOOLCHAIN_FILE=scripts/console/ps4-toolchain.cmake
#
# Environment: PS4_KIT (default ~/ps4-kit), OPENORBIS, PS4_SYSROOT (see ps4-kit's README).
if (DEFINED ENV{PS4_KIT})
    set(PS4_KIT_DIR $ENV{PS4_KIT})
else ()
    set(PS4_KIT_DIR $ENV{HOME}/ps4-kit)
endif ()
include(${PS4_KIT_DIR}/toolchain/ps4-kit-toolchain.cmake)

set(CMAKE_SYSTEM_NAME FreeBSD)
set(CMAKE_SYSTEM_VERSION 12)
set(PS4 TRUE)
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES ${CMAKE_TRY_COMPILE_PLATFORM_VARIABLES} PS4_KIT_DIR)
