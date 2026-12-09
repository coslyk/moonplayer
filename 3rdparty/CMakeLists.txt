
#### danmaku2ass ####
add_subdirectory(danmaku2ass_cpp)

#### hlsdl ####
if (APPLE)
    # Fix CMake's search for Homebrew's OpenSSL, see https://stackoverflow.com/a/62063357
    find_program(BREW_EXECUTABLE brew)
    if (BREW_EXECUTABLE)
        execute_process(COMMAND ${BREW_EXECUTABLE} --prefix openssl
            OUTPUT_VARIABLE OPENSSL_ROOT_DIR
            OUTPUT_STRIP_TRAILING_WHITESPACE)
    endif()
    if (NOT OPENSSL_ROOT_DIR)
        set(OPENSSL_ROOT_DIR /usr/local/opt/openssl)
    endif()
endif()

add_subdirectory(hlsdl)

if (UNIX)
    # Keep the name MoonPlayer looks for, see src/platform/paths_linux.cpp
    set_target_properties(hlsdl PROPERTIES OUTPUT_NAME moonplayer-hlsdl)
endif()
