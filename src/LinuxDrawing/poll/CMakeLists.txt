cmake_minimum_required(VERSION 3.20)

add_executable(linux_poll)

target_sources(
    linux_poll PRIVATE
    poll.c
    device.c
    write.c
)

set_target_properties(linux_poll PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ../../../
)

add_custom_command(
    TARGET linux_poll POST_BUILD
    COMMAND sudo chown :input "$<TARGET_FILE:linux_poll>"
    COMMAND sudo chmod g+s "$<TARGET_FILE:linux_poll>"
)

