cmake_minimum_required(VERSION 3.22)
project(VenusLimiter VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                     GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(VenusLimiter
    PRODUCT_NAME "VENUS LIMITER"
    COMPANY_NAME "Venus Audio"
    PLUGIN_MANUFACTURER_CODE Vnus
    PLUGIN_CODE Vlim
    FORMATS VST3
    VST3_CATEGORIES Fx Dynamics)

target_sources(VenusLimiter PRIVATE Source/Plugin.cpp)
target_compile_definitions(VenusLimiter PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(VenusLimiter
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
