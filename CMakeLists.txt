cmake_minimum_required(VERSION 3.22)

project(nux VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ---------------------------------------------------------------------------
# Build options
# ---------------------------------------------------------------------------
set(NUX_JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")
option(NUX_ENABLE_ASIO "Enable Steinberg ASIO support on Windows (requires NUX_ASIO_SDK_DIR)" OFF)
set(NUX_ASIO_SDK_DIR "" CACHE PATH "Path to Steinberg ASIO SDK root folder (when NUX_ENABLE_ASIO=ON)")

# ---------------------------------------------------------------------------
# JUCE 8 (fetched automatically at configure time if NUX_JUCE_DIR is not set)
# ---------------------------------------------------------------------------
if(NUX_JUCE_DIR)
    add_subdirectory(${NUX_JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.6
        GIT_SHALLOW    ON
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# ---------------------------------------------------------------------------
# nux Studio DAW application
# ---------------------------------------------------------------------------
juce_add_gui_app(nux
    PRODUCT_NAME "nux"
    COMPANY_NAME "nux"
    VERSION      ${PROJECT_VERSION}
    BUNDLE_ID    "com.nux.daw"
    ICON_BIG     "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"
    ICON_SMALL   "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"
)

target_sources(nux PRIVATE
    Source/Main.cpp
    Source/Engine/Track.cpp
    Source/Engine/AudioEngine.cpp
    Source/UI/ArrangementView.cpp
    Source/UI/MixerView.cpp
    Source/UI/SynthEditorView.cpp
    Source/UI/StepSequencerView.cpp
    Source/UI/PianoRoll.cpp
    Source/UI/TransportBar.cpp
    Source/UI/MainComponent.cpp
)

target_include_directories(nux PRIVATE Source)

if(NUX_ENABLE_ASIO AND WIN32)
    if(NOT NUX_ASIO_SDK_DIR)
        message(FATAL_ERROR "NUX_ENABLE_ASIO is ON, please specify -DNUX_ASIO_SDK_DIR=<path/to/asiosdk>")
    endif()
    set(NUX_JUCE_ASIO_FLAG 1)
    target_include_directories(nux PRIVATE "${NUX_ASIO_SDK_DIR}/common")
else()
    set(NUX_JUCE_ASIO_FLAG 0)
endif()

target_compile_definitions(nux PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    JUCE_ASIO=${NUX_JUCE_ASIO_FLAG}
    JUCE_WASAPI=1
    JUCE_DIRECTSOUND=1
    JUCE_REPORT_APP_USAGE=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
)

target_link_libraries(nux PRIVATE
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_data_structures
    juce::juce_dsp
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    PRIVATE
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

if(MSVC)
    target_compile_options(nux PRIVATE /MP /utf-8)
    target_link_libraries(nux PRIVATE juce::juce_recommended_lto_flags)
endif()

# ---------------------------------------------------------------------------
# Automated self-test target (CTest)
# ---------------------------------------------------------------------------
enable_testing()
add_test(NAME nux_self_test COMMAND nux --self-test)
