# PS4 OpenGL check: GL 4.1 core through ps4gl (Mesa zink over ps4-kit's RADV).
# Build with scripts/console/ps4/build-gl-test.sh, or:
#   PS4_MESA_BUILD=<mesa zink build dir> cmake -S tools/console/gl_test -B build-ps4-gltest -G Ninja \
#         -DCMAKE_TOOLCHAIN_FILE=scripts/console/ps4-toolchain.cmake
#   ninja -C build-ps4-gltest   -> gl_test_eboot/eboot.bin
cmake_minimum_required(VERSION 3.20)
project(gl_test C CXX ASM)
set(PS4_KIT_NETFS OFF CACHE BOOL "" FORCE)
include(${PS4_KIT_DIR}/ps4-kit.cmake)

set(OG_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../..)
add_executable(gl_test main.cpp ${OG_ROOT}/third-party/glad/src/glad.c)
target_compile_features(gl_test PRIVATE cxx_std_20)
target_include_directories(gl_test PRIVATE ${OG_ROOT}/third-party/glad/include
                           ${PS4_MESA_SRC}/src/gallium/frontends/ps4gl)

include(${OG_ROOT}/scripts/console/ps4/ps4gl.cmake)
ps4gl_link(gl_test)
ps4_kit_app(gl_test)
target_link_options(gl_test PRIVATE --undefined=getaddrinfo --undefined=statvfs --undefined=fstatvfs)
