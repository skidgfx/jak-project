if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  if(OG_CONSOLE_BUILD)
    # keep the cross-compile flags (target, sysroot) from the toolchain
    string(APPEND CMAKE_CXX_FLAGS " -O3")
  else()
    set(CMAKE_CXX_FLAGS "-O3")
  endif()
elseif(MSVC)
  set(CMAKE_CXX_FLAGS "/EHsc")
endif()


add_library(stb_image stb_image.cpp)

