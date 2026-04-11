cmake_minimum_required(VERSION 3.21)
project(FBPostScraper LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── WebView2 SDK location ────────────────────────────────────────────────────
# Preferred: place the NuGet package under third_party/Microsoft.Web.WebView2/
# The layout expected:
#   third_party/Microsoft.Web.WebView2/build/native/include/   -- headers
#   third_party/Microsoft.Web.WebView2/build/native/x64/       -- libs
#
# Alternatively, set WEBVIEW2_SDK_ROOT as a cmake cache variable or env var.
if(NOT DEFINED WEBVIEW2_SDK_ROOT)
    if(DEFINED ENV{WEBVIEW2_SDK_ROOT})
        set(WEBVIEW2_SDK_ROOT "$ENV{WEBVIEW2_SDK_ROOT}")
    else()
        set(WEBVIEW2_SDK_ROOT "${CMAKE_SOURCE_DIR}/third_party/Microsoft.Web.WebView2")
    endif()
endif()

set(WEBVIEW2_INCLUDE "${WEBVIEW2_SDK_ROOT}/build/native/include")
set(WEBVIEW2_LIB_DIR "${WEBVIEW2_SDK_ROOT}/build/native/x64")

if(NOT EXISTS "${WEBVIEW2_INCLUDE}/WebView2.h")
    message(WARNING
        "WebView2.h not found at ${WEBVIEW2_INCLUDE} -- "
        "project will configure but won't compile until the SDK is placed there. "
        "See third_party/README.md for instructions.")
endif()

# ── Source files ─────────────────────────────────────────────────────────────
set(SOURCES
    src/main.cpp
    src/AppState.cpp
    src/WebViewHost.cpp
    src/Scraper.cpp
    src/CsvExporter.cpp
    src/Utils.cpp
    res/resource.rc
)

# ── Executable ───────────────────────────────────────────────────────────────
add_executable(FBPostScraper WIN32 ${SOURCES})

target_include_directories(FBPostScraper PRIVATE
    include
    "${WEBVIEW2_INCLUDE}"
)

# Prefer static loader; fall back to import lib
find_library(WEBVIEW2_LIB
    NAMES WebView2LoaderStatic WebView2Loader
    PATHS "${WEBVIEW2_LIB_DIR}"
    NO_DEFAULT_PATH
)

if(NOT WEBVIEW2_LIB)
    message(WARNING
        "WebView2 library not found in ${WEBVIEW2_LIB_DIR} -- "
        "link will fail until the SDK is placed there.")
    set(WEBVIEW2_LIB "")
endif()
message(STATUS "Using WebView2 lib: ${WEBVIEW2_LIB}")

target_link_libraries(FBPostScraper PRIVATE
    "${WEBVIEW2_LIB}"
    user32 gdi32 comctl32 ole32 oleaut32 shlwapi shell32 comdlg32
    uxtheme version uuid
)

# Disable the auto-generated manifest — we embed our own via resource.rc
if(MSVC)
    target_link_options(FBPostScraper PRIVATE /MANIFEST:NO)
endif()

# MSVC-specific flags
if(MSVC)
    target_compile_options(FBPostScraper PRIVATE
        /W3
        /utf-8
        /MP
    )
    # Suppress noisy deprecation warnings from Win32 headers
    target_compile_definitions(FBPostScraper PRIVATE
        _CRT_SECURE_NO_WARNINGS
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        UNICODE
        _UNICODE
    )
endif()
