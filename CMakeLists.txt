cmake_minimum_required(VERSION 3.24)
project(Riffbox VERSION 2.2.0 LANGUAGES C CXX)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Static libraries and NAM objects are linked into the VST3 shared object.
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()
if(APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 20)
endif()
set(CMAKE_CXX_STANDARD 20)
include(FetchContent)
FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.6 GIT_SHALLOW TRUE)
FetchContent_Declare(nam GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git GIT_TAG v0.6.2 SOURCE_SUBDIR skip_tools)
FetchContent_MakeAvailable(juce nam)
file(GLOB_RECURSE models CONFIGURE_DEPENDS "${nam_SOURCE_DIR}/NAM/*.cpp")
juce_add_plugin(Riffbox COMPANY_NAME Riffbox PLUGIN_MANUFACTURER_CODE Riff PLUGIN_CODE Rfbx FORMATS VST3 PRODUCT_NAME Riffbox)
# Link every factory object directly so static registration survives archive extraction.
add_library(NamModels OBJECT ${models})
target_include_directories(NamModels PRIVATE ${nam_SOURCE_DIR}/Dependencies/eigen ${nam_SOURCE_DIR}/Dependencies/nlohmann)
target_compile_definitions(NamModels PRIVATE NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST NOMINMAX)
target_compile_definitions(Riffbox PRIVATE NAM_ENABLE_A2_FAST)
juce_add_binary_data(RiffboxFonts HEADER_NAME RiffboxFonts.h NAMESPACE RiffboxFonts
    SOURCES Fonts/Montserrat-Regular.ttf Fonts/OFL.txt)
target_link_libraries(Riffbox PRIVATE RiffboxFonts)
target_sources(Riffbox PRIVATE Plugin.cpp)
target_link_libraries(Riffbox_VST3 PRIVATE NamModels)
target_include_directories(Riffbox PRIVATE ${nam_SOURCE_DIR} ${nam_SOURCE_DIR}/Dependencies/eigen ${nam_SOURCE_DIR}/Dependencies/nlohmann)
target_compile_definitions(Riffbox PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 NAM_SAMPLE_FLOAT NOMINMAX)
target_link_libraries(Riffbox PRIVATE juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)

enable_testing()
add_executable(RiffboxRoutingTest EXCLUDE_FROM_ALL RoutingTest.cpp)
target_link_libraries(RiffboxRoutingTest PRIVATE Riffbox NamModels)
target_compile_definitions(RiffboxRoutingTest PRIVATE NAM_EXAMPLES="${nam_SOURCE_DIR}/example_models/")
target_include_directories(RiffboxRoutingTest PRIVATE ${juce_SOURCE_DIR}/modules)
target_compile_definitions(RiffboxRoutingTest PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1)
add_test(NAME routing COMMAND RiffboxRoutingTest)
set_tests_properties(routing PROPERTIES ENVIRONMENT "RIFFBOX_SETTINGS_DIR=${CMAKE_BINARY_DIR}/test-settings")


add_custom_target(RiffboxPackage ALL
    COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${CMAKE_BINARY_DIR}" -C "$<CONFIG>" --output-on-failure --no-tests=error
    COMMAND "${CMAKE_COMMAND}" "-DVERSION=${PROJECT_VERSION}" "-DCONFIG=$<CONFIG>"
        "-DROOT=${CMAKE_BINARY_DIR}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}" "-DSYSTEM=${CMAKE_SYSTEM_NAME}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/Package.cmake"
    DEPENDS Riffbox_VST3 RiffboxRoutingTest
    VERBATIM)

