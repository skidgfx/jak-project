# OpenGOAL Console Setup: makes the game data from the player's disc with the extractor next to
# it, then sends it to a PS4 over FTP. A desktop tool, built with the other PC tools.
add_executable(console_setup WIN32
        main.cpp
        ftp_client.cpp
        process_runner.cpp)
set_target_properties(console_setup PROPERTIES OUTPUT_NAME "opengoal-console-setup")
target_link_libraries(console_setup imgui stb_image)
if(WIN32)
    target_link_libraries(console_setup ws2_32)
    target_sources(console_setup PRIVATE console_setup.rc)
endif()
