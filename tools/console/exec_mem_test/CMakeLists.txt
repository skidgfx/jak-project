# PS4 build of the executable-memory check (the PS5 build uses the Makefile).
#   cmake -S tools/console/exec_mem_test -B build-ps4-memtest -G Ninja \
#         -DCMAKE_TOOLCHAIN_FILE=scripts/console/ps4-toolchain.cmake
#   ninja -C build-ps4-memtest   -> exec_mem_test_eboot/eboot.bin
cmake_minimum_required(VERSION 3.20)
project(exec_mem_test C CXX ASM)
set(PS4_KIT_NETFS OFF CACHE BOOL "" FORCE)
include(${PS4_KIT_DIR}/ps4-kit.cmake)
add_executable(exec_mem_test exec_mem_test.c)
ps4_kit_app(exec_mem_test)
# the kit wraps these and calls the C library's; pull those members in for this small program
target_link_options(exec_mem_test PRIVATE --undefined=getaddrinfo --undefined=statvfs --undefined=fstatvfs)
