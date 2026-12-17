# CMake 3.21+; run from a Visual Studio Developer Command Prompt.
cmake_minimum_required(VERSION 3.21)
set(CMAKE_GET_RUNTIME_DEPENDENCIES_PLATFORM "windows+pe")
set(CMAKE_GET_RUNTIME_DEPENDENCIES_TOOL "dumpbin")
set(CMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND "${DUMPBIN}")
file(GET_RUNTIME_DEPENDENCIES
    EXECUTABLES "${STAGE}/nativeai.exe" "${STAGE}/llama-cli.exe"
    DIRECTORIES "${ENGINE_DIR}" "${RUNTIME_DIR}"
    PRE_EXCLUDE_REGEXES "^[Aa][Pp][Ii]-[Mm][Ss]-" "^[Ee][Xx][Tt]-[Mm][Ss]-"
    RESOLVED_DEPENDENCIES_VAR deps
    UNRESOLVED_DEPENDENCIES_VAR missing
    CONFLICTING_DEPENDENCIES_PREFIX conflict)
if(missing OR conflict_FILENAMES)
    message(FATAL_ERROR "Unresolved or conflicting runtime DLLs: ${missing}; ${conflict_FILENAMES}")
endif()
file(TO_CMAKE_PATH "$ENV{SystemRoot}" system_root)
string(TOLOWER "${system_root}/" system_root)
foreach(dep IN LISTS deps)
    get_filename_component(name "${dep}" NAME)
    string(TOLOWER "${name}" lower_name)
    string(TOLOWER "${dep}" lower_path)
    string(FIND "${lower_path}" "${system_root}" system_prefix)
    if(lower_name MATCHES "^(vcruntime|msvcp|msvcr|concrt|vcomp)[0-9].*\\.dll$")
        # Never copy Microsoft redistributables out of System32; require approved redistributable files.
        if(NOT EXISTS "${RUNTIME_DIR}/${name}")
            message(FATAL_ERROR "Provide approved app-local redistributable ${name} in RUNTIME_DIR")
        endif()
        set(dep "${RUNTIME_DIR}/${name}")
    elseif(system_prefix EQUAL 0)
        continue()
    endif()
    if(EXISTS "${STAGE}/${name}")
        file(SHA256 "${dep}" source_hash)
        file(SHA256 "${STAGE}/${name}" staged_hash)
        if(NOT source_hash STREQUAL staged_hash)
            message(FATAL_ERROR "DLL collision: ${name}")
        endif()
    else()
        file(COPY "${dep}" DESTINATION "${STAGE}")
    endif()
endforeach()
