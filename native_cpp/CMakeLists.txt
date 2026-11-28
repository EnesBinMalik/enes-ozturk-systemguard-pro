cmake_minimum_required(VERSION 3.20)
project(EnesSystemGuardPro VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(EnesSystemGuardPro WIN32
    main.cpp
    SystemMonitor.cpp
    SystemOptimizer.cpp
)

target_compile_definitions(EnesSystemGuardPro PRIVATE
    UNICODE
    _UNICODE
    _WIN32_WINNT=0x0A00
    WINVER=0x0A00
)

if(MSVC)
    target_compile_options(EnesSystemGuardPro PRIVATE /W4 /O2 /utf-8 /MT)
    set_target_properties(EnesSystemGuardPro PROPERTIES
        LINK_FLAGS "/SUBSYSTEM:WINDOWS"
    )
else()
    target_compile_options(EnesSystemGuardPro PRIVATE -O2 -Wall -Wextra -municode)
    target_link_options(EnesSystemGuardPro PRIVATE -municode -mwindows -static -static-libgcc -static-libstdc++)
endif()

target_link_libraries(EnesSystemGuardPro PRIVATE
    d2d1
    dwrite
    pdh
    iphlpapi
    psapi
    ws2_32
    shell32
    ole32
    user32
    gdi32
    advapi32
)
