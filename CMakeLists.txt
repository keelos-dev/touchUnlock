cmake_minimum_required(VERSION 3.20)
project(touchUnlock LANGUAGES CXX RC)

if(NOT WIN32)
    message(FATAL_ERROR "The Windows side builds on Windows only. The Mac app is in mac/ (see README.md).")
endif()

# The version is worked out at every build from git (windows/common/version.cmake).
# Published builds fix it with -DTU_VERSION=<major.minor>-<commit>-<UTC time> (tools/package-windows.ps1).
set(TU_VERSION "" CACHE STRING "Fixed version string; empty: from git at build time")
set(TU_VERSION_H ${CMAKE_BINARY_DIR}/generated/version.h)
add_custom_target(tu_version ALL
    COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DOUTPUT=${TU_VERSION_H}
            "-DFIXED_VERSION=${TU_VERSION}" -P ${CMAKE_SOURCE_DIR}/windows/common/version.cmake
    BYPRODUCTS ${TU_VERSION_H}
    VERBATIM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static CRT: LogonUI must load the DLL without a VC++ redistributable present.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/W4> $<$<COMPILE_LANGUAGE:CXX>:/utf-8>
                    $<$<COMPILE_LANGUAGE:CXX>:/permissive->)
add_compile_definitions(UNICODE _UNICODE NOMINMAX)
include_directories(windows/common ${CMAKE_BINARY_DIR}/generated)
# Fixed output paths: TouchUnlock.exe embeds the other two by path (single-config generators, e.g. Ninja).
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Shared by the service and the configuration app.
add_library(tu_core STATIC
    windows/service/config.cpp
    windows/service/crypto.cpp
    windows/service/log.cpp
    windows/service/pairing.cpp
)
target_include_directories(tu_core PUBLIC windows/service)
target_compile_definitions(tu_core PUBLIC WIN32_LEAN_AND_MEAN)
target_link_libraries(tu_core PUBLIC bcrypt crypt32 advapi32 shell32 ole32 wtsapi32)
add_dependencies(tu_core tu_version)  # everything that includes version.h links tu_core

add_executable(TouchUnlockService
    windows/service/main.cpp
    windows/service/commands.cpp
    windows/service/net_server.cpp
    windows/service/pipe_server.cpp
    windows/service/wake.cpp
)
target_link_libraries(TouchUnlockService PRIVATE tu_core ws2_32 iphlpapi)
add_dependencies(TouchUnlockService tu_version)

add_library(TouchUnlockCredProv SHARED
    windows/credprov/dll.cpp
    windows/credprov/provider.cpp
    windows/credprov/credential.cpp
    windows/credprov/kerb_logon.cpp
    windows/credprov/pipe_client.cpp
    windows/credprov/input_watch.cpp
    windows/credprov/tile_image.cpp
    windows/credprov/guids.cpp
    windows/credprov/credprov.def
    windows/service/log.cpp
)
# Logs to %ProgramData%/touchUnlock/credprov.log (LogonUI runs it as SYSTEM).
target_include_directories(TouchUnlockCredProv PRIVATE windows/service)
target_link_libraries(TouchUnlockCredProv PRIVATE secur32 advapi32 shlwapi ole32 shell32)

# TouchUnlock.exe: configuration, install and upgrade. Carries the service and the
# credential provider as resources, so one file installs everything.
set(TU_PAYLOAD_SERVICE ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/TouchUnlockService.exe)
set(TU_PAYLOAD_CREDPROV ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/TouchUnlockCredProv.dll)
set(TU_PAYLOAD_RC ${CMAKE_BINARY_DIR}/generated/payload.rc)
file(WRITE ${TU_PAYLOAD_RC}
"201 RCDATA \"${TU_PAYLOAD_SERVICE}\"
202 RCDATA \"${TU_PAYLOAD_CREDPROV}\"
")
set_source_files_properties(${TU_PAYLOAD_RC} PROPERTIES
    OBJECT_DEPENDS "${TU_PAYLOAD_SERVICE};${TU_PAYLOAD_CREDPROV}")

add_executable(TouchUnlock WIN32
    windows/app/main.cpp
    windows/app/dialog.cpp
    windows/app/style.cpp
    windows/app/installer.cpp
    windows/app/updater.cpp
    windows/app/http.cpp
    windows/app/app.rc
    windows/app/app.manifest
    ${TU_PAYLOAD_RC}
)
add_dependencies(TouchUnlock TouchUnlockService TouchUnlockCredProv tu_version)
target_link_libraries(TouchUnlock PRIVATE tu_core winhttp windowsapp comctl32 shell32 ole32 advapi32)
# app.manifest sets requireAdministrator; the linker's own UAC snippet would clash with it.
target_link_options(TouchUnlock PRIVATE /MANIFESTUAC:NO)
