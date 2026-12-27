cmake_minimum_required(VERSION 3.21)
project(MacroWorks VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Vendored Zstandard (static library, zero external DLLs)
file(GLOB ZSTD_COMMON_SRCS     "third_party/zstd/lib/common/*.c")
file(GLOB ZSTD_COMPRESS_SRCS   "third_party/zstd/lib/compress/*.c")
file(GLOB ZSTD_DECOMPRESS_SRCS "third_party/zstd/lib/decompress/*.c")

add_library(zstd_static STATIC
    ${ZSTD_COMMON_SRCS}
    ${ZSTD_COMPRESS_SRCS}
    ${ZSTD_DECOMPRESS_SRCS}
)
target_include_directories(zstd_static PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/zstd/lib
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/zstd/lib/common
)
target_compile_definitions(zstd_static PRIVATE
    ZSTD_DISABLE_ASM=1
    ZSTD_MULTITHREAD=0
)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(zstd_static PRIVATE -O2 -Wno-unused-function -Wno-unused-parameter)
endif()

if(WIN32)
    add_executable(MacroWorks WIN32
        src/macro_format.cpp
        src/settings.cpp
        src/settings_win.cpp
        src/data_folder.cpp
        src/data_folder_win.cpp
        src/logger.cpp
        src/recorder.cpp
        src/player.cpp
        src/macro_io.cpp
        src/main_window.cpp
        src/options_window.cpp
        src/main.cpp
        resources/app.rc
    )

    target_include_directories(MacroWorks PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )

    target_compile_definitions(MacroWorks PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _WIN32_WINNT=0x0A00
        NTDDI_VERSION=0x0A000000
    )

    target_link_libraries(MacroWorks PRIVATE
        zstd_static
        d2d1
        dwrite
        dwmapi
        winmm
        comdlg32
        ole32
        uuid
        user32
        gdi32
        shell32
        advapi32
    )

    if(MINGW)
        target_compile_options(MacroWorks PRIVATE -Wall -Wextra -Wpedantic -O2)
        target_link_options(MacroWorks PRIVATE
            -municode
            -static
            -static-libgcc
            -static-libstdc++
            -Wl,--gc-sections
            -s
        )
    elseif(MSVC)
        target_compile_options(MacroWorks PRIVATE /W4 /O2 /MT)
    endif()
endif()
