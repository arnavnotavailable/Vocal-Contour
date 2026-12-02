cmake_minimum_required(VERSION 3.22)
project(VocalContour VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(VC_BUILD_UI_SNAPSHOT "Build headless UI PNG snapshot tool" OFF)
set(VOCALCONTOUR_JUCE_DIR "" CACHE PATH "Optional path to an existing local JUCE source directory")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE EXCLUDE_FROM_ALL)
elseif(VOCALCONTOUR_JUCE_DIR AND EXISTS "${VOCALCONTOUR_JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${VOCALCONTOUR_JUCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        454fe891ac
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_binary_data(VocalContourAssets SOURCES
    assets/DMSerifDisplay-Regular.ttf
    assets/DMSans-Regular.ttf
    assets/DMSans-Medium.ttf
    assets/DMMono-Regular.ttf
    assets/DMMono-Medium.ttf)

juce_add_plugin(VocalContour
    COMPANY_NAME "Vocal Contour"
    BUNDLE_ID "com.vocalcontour.plugin"
    PLUGIN_MANUFACTURER_CODE Vcnt
    PLUGIN_CODE Vcon
    FORMATS VST3 ${VC_EXTRA_FORMATS}
    PRODUCT_NAME "Vocal Contour"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES "Fx" "Pitch Shift"
    VST3_AUTO_MANIFEST FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(VocalContour PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp)

target_include_directories(VocalContour PRIVATE src)

target_compile_definitions(VocalContour PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

target_link_libraries(VocalContour
    PRIVATE
        VocalContourAssets
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

if(MINGW)
    # the plugin must not depend on MinGW runtime DLLs being installed
    target_link_options(VocalContour PRIVATE -static -static-libgcc -static-libstdc++)
endif()

if(VC_BUILD_UI_SNAPSHOT)
    juce_add_console_app(VocalContourSnapshot PRODUCT_NAME "VocalContourSnapshot")
    target_sources(VocalContourSnapshot PRIVATE
        src/PluginProcessor.cpp
        src/PluginEditor.cpp
        test/render_ui_preview.cpp)
    target_include_directories(VocalContourSnapshot PRIVATE src)
    target_compile_definitions(VocalContourSnapshot PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0)
    target_link_libraries(VocalContourSnapshot
        PRIVATE
            VocalContourAssets
            juce::juce_audio_utils
            juce::juce_audio_formats
        PUBLIC
            juce::juce_recommended_config_flags)
endif()
