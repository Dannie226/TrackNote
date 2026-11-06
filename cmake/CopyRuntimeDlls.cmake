# Copies the DLLs an executable needs from the compiler's folder (curl,
# OpenSSL, libstdc++ and what they pull in) next to it, so it runs from
# Explorer without that folder on PATH. Windows' own DLLs are left out.
#
# Run after a build with:
#   cmake -DEXE=<path to exe> -DSEARCH_DIRS=<folders with DLLs> -P CopyRuntimeDlls.cmake

if(POLICY CMP0207)
    cmake_policy(SET CMP0207 NEW) # compare paths with forward slashes
endif()

file(GET_RUNTIME_DEPENDENCIES
    EXECUTABLES "${EXE}"
    RESOLVED_DEPENDENCIES_VAR found
    UNRESOLVED_DEPENDENCIES_VAR missing
    CONFLICTING_DEPENDENCIES_PREFIX conflict
    DIRECTORIES ${SEARCH_DIRS}
    PRE_EXCLUDE_REGEXES "^api-ms-" "^ext-ms-"
    POST_EXCLUDE_REGEXES "^[A-Za-z]:/[Ww][Ii][Nn][Dd][Oo][Ww][Ss]/"
)

# The same DLL can turn up in several folders on PATH (Git for Windows
# ships its own OpenSSL and curl, for one). Take the compiler's copy, since
# that's what the exe was linked against
foreach(name IN LISTS conflict_FILENAMES)
    set(pick "")
    foreach(candidate IN LISTS conflict_${name})
        file(TO_CMAKE_PATH "${candidate}" candidate)
        foreach(dir IN LISTS SEARCH_DIRS)
            file(TO_CMAKE_PATH "${dir}" dir)
            if(NOT pick AND candidate MATCHES "^${dir}/")
                set(pick "${candidate}")
            endif()
        endforeach()
    endforeach()
    if(NOT pick)
        list(GET conflict_${name} 0 pick)
    endif()
    list(APPEND found "${pick}")
endforeach()

get_filename_component(dest "${EXE}" DIRECTORY)
file(TO_CMAKE_PATH "${dest}" dest)
foreach(dll IN LISTS found)
    file(TO_CMAKE_PATH "${dll}" dll)
    get_filename_component(dll_dir "${dll}" DIRECTORY)
    if(NOT dll_dir STREQUAL dest) # already next to the exe
        file(COPY "${dll}" DESTINATION "${dest}")
    endif()
endforeach()

if(missing)
    message(WARNING "Couldn't find these DLLs for ${EXE}: ${missing}")
endif()
