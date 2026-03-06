cmake_minimum_required(VERSION 3.22)
project(PitchEditor VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# ── Fetch JUCE ───────────────────────────────────────────────────────────────
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        7.0.9
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# ── Fetch RubberBand ─────────────────────────────────────────────────────────
FetchContent_Declare(rubberband
    GIT_REPOSITORY https://github.com/breakfastquay/rubberband.git
    GIT_TAG        v3.3.0
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(rubberband)

# ── App target ───────────────────────────────────────────────────────────────
juce_add_gui_app(PitchEditor
    PRODUCT_NAME    "Pitch Editor"
    COMPANY_NAME    "PitchEditor"
    BUNDLE_ID       "com.pitcheditor.app"
    VERSION         "1.0.0"
)

target_sources(PitchEditor PRIVATE
    Source/Main.cpp
    Source/MainComponent.cpp
    Source/AudioEngine.cpp
    Source/PitchAnalyser.cpp
    Source/NoteSegmenter.cpp
    Source/NoteEditorComponent.cpp
    # RubberBand single-file build: compiles the entire library in one TU
    ${rubberband_SOURCE_DIR}/single/RubberBandSingle.cpp
)

target_compile_definitions(PitchEditor PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:PitchEditor,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:PitchEditor,JUCE_VERSION>"
    # Tell RubberBand to use its built-in FFT and resampler (no extra deps)
    RUBBERBAND_ENABLE_FFTW=0
    USE_BUILTIN_FFT=1
    USE_BQRESAMPLER=1
    NOMINMAX   # prevent Windows.h min/max macros clashing
)

target_include_directories(PitchEditor PRIVATE
    ${rubberband_SOURCE_DIR}
)

target_link_libraries(PitchEditor PRIVATE
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_data_structures
    juce::juce_dsp
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)