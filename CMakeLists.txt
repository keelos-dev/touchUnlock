cmake_minimum_required(VERSION 3.20)
project(touchUnlock LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "The Windows side builds on Windows only. The Mac app is in mac/ (see README.md).")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static CRT: LogonUI must load the DLL without a VC++ redistributable present.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_compile_options(/W4 /utf-8 /permissive-)
add_compile_definitions(UNICODE _UNICODE NOMINMAX)

add_executable(TouchUnlockService
    windows/service/main.cpp
    windows/service/commands.cpp
    windows/service/config.cpp
    windows/service/crypto.cpp
    windows/service/log.cpp
    windows/service/net_server.cpp
    windows/service/pairing.cpp
    windows/service/pipe_server.cpp
)
target_include_directories(TouchUnlockService PRIVATE windows/common)
target_compile_definitions(TouchUnlockService PRIVATE WIN32_LEAN_AND_MEAN)
target_link_libraries(TouchUnlockService PRIVATE ws2_32 bcrypt crypt32 advapi32 shell32 ole32 wtsapi32)

add_library(TouchUnlockCredProv SHARED
    windows/credprov/dll.cpp
    windows/credprov/provider.cpp
    windows/credprov/credential.cpp
    windows/credprov/kerb_logon.cpp
    windows/credprov/pipe_client.cpp
    windows/credprov/credprov.def
)
target_include_directories(TouchUnlockCredProv PRIVATE windows/common)
target_link_libraries(TouchUnlockCredProv PRIVATE secur32 advapi32 shlwapi ole32)
