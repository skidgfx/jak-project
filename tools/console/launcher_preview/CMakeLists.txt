# The PS4 launcher (game/system/ps4/ps4_launcher.cpp) in a window on the PC, to work on it and test
# it without a console. Not part of the normal build: ninja launcher_preview.
add_executable(launcher_preview
        main.cpp
        ${CMAKE_SOURCE_DIR}/game/system/ps4/ps4_disc_copy.cpp
        ${CMAKE_SOURCE_DIR}/game/system/ps4/ps4_game_builder.cpp
        ${CMAKE_SOURCE_DIR}/game/system/ps4/ps4_game_data.cpp
        ${CMAKE_SOURCE_DIR}/game/system/ps4/ps4_launcher.cpp
        ${CMAKE_SOURCE_DIR}/third-party/glad/src/glad.c
        ${CMAKE_SOURCE_DIR}/third-party/qrcodegen/qrcodegen.c)
target_link_libraries(launcher_preview extractor_steps common imgui SDL3::SDL3)
