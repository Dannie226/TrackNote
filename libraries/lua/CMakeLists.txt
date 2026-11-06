cmake_minimum_required(VERSION 3.20)

# Lua 5.4.7 from https://www.lua.org/ftp/lua-5.4.7.tar.gz, runs the plugins.
# Only the library: lua.c and luac.c (the standalone programs) are left out
add_library(lua STATIC
    src/lapi.c
    src/lauxlib.c
    src/lbaselib.c
    src/lcode.c
    src/lcorolib.c
    src/lctype.c
    src/ldblib.c
    src/ldebug.c
    src/ldo.c
    src/ldump.c
    src/lfunc.c
    src/lgc.c
    src/linit.c
    src/liolib.c
    src/llex.c
    src/lmathlib.c
    src/lmem.c
    src/loadlib.c
    src/lobject.c
    src/lopcodes.c
    src/loslib.c
    src/lparser.c
    src/lstate.c
    src/lstring.c
    src/lstrlib.c
    src/ltable.c
    src/ltablib.c
    src/ltm.c
    src/lundump.c
    src/lutf8lib.c
    src/lvm.c
    src/lzio.c
)

# Built as C++, so a Lua error unwinds with an exception and the plugin
# code's destructors run. As C it would longjmp past them. Include lua.h,
# lauxlib.h and lualib.h directly, not lua.hpp, whose extern "C" would
# look for C names that don't exist
get_target_property(LUA_SOURCES lua SOURCES)
set_source_files_properties(${LUA_SOURCES} PROPERTIES LANGUAGE CXX)
target_include_directories(lua PUBLIC src)

# mkstemp instead of tmpnam on macOS and Linux. Plugins can't load C
# modules, so LUA_USE_DLOPEN stays off and no -ldl is needed
if(UNIX)
    target_compile_definitions(lua PRIVATE LUA_USE_POSIX)
endif()
if(MSVC)
    target_compile_definitions(lua PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
