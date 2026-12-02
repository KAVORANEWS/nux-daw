cmake_minimum_required(VERSION 3.22)

project(nux VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ---------------------------------------------------------------------------
# JUCE (fetched automatically at configure time)
# To use a local checkout instead:  cmake -B build -DNUX_JUCE_DIR=C:/path/to/JUCE
# ---------------------------------------------------------------------------
set(NUX_JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")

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
# nux application
# ---------------------------------------------------------------------------
juce_add_gui_app(nux
    PRODUCT_NAME "nux"
    COMPANY_NAME "nux"
    VERSION ${PROJECT_VERSION}
    BUNDLE_ID "com.nux.daw"
)

target_sources(nux PRIVATE
    Source/Main.cpp
    Source/Engine/Track.cpp
    Source/Engine/AudioEngine.cpp
    Source/UI/ArrangementView.cpp
    Source/UI/MixerView.cpp
    Source/UI/PianoRoll.cpp
    Source/UI/TransportBar.cpp
    Source/UI/MainComponent.cpp
)

target_include_directories(nux PRIVATE Source)

target_compile_definitions(nux PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_ASIO=0
    JUCE_WASAPI=1
    JUCE_DIRECTSOUND=1
    JUCE_DISPLAY_SPLASH_SCREEN=0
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
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

if(MSVC)
    target_compile_options(nux PRIVATE /MP)
endif()
