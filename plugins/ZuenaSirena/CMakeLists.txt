add_library(sirena_core STATIC
    Source/Core/PitchDetector.cpp
    Source/Core/Corrector.cpp
    Source/Core/Shifters.cpp
    Source/Core/SirenaEngine.cpp)
target_include_directories(sirena_core PUBLIC Source/Core)
target_compile_features(sirena_core PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(sirena_core PRIVATE /W4 /WX /permissive- /utf-8)
else()
    target_compile_options(sirena_core PRIVATE -Wall -Wextra -Werror)
endif()

juce_add_plugin(ZuenaSirena
    COMPANY_NAME "ZUENA"
    BUNDLE_ID "com.zuena.sirena"
    PLUGIN_MANUFACTURER_CODE Zuen
    PLUGIN_CODE Zsr1
    FORMATS VST3
    PRODUCT_NAME "ZUENA Sirena"
    VERSION 0.1.0
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx "Pitch Shift"
    VST3_AUTO_MANIFEST FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

if(WIN32)
    get_target_property(sirena_generated ZuenaSirena JUCE_GENERATED_SOURCES_DIRECTORY)
    get_target_property(sirena_info ZuenaSirena JUCE_INFO_FILE)
    add_custom_command(OUTPUT "${sirena_generated}/ZuenaSirena_resources.rc" APPEND DEPENDS "${sirena_info}")
endif()
target_sources(ZuenaSirena PRIVATE Source/Processor.cpp Source/State/Parameters.cpp Source/UI/Editor.cpp)
target_link_libraries(ZuenaSirena PRIVATE sirena_core zeq_resources juce::juce_audio_processors
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
# Solo se usan notas MIDI: sin los 2080 parámetros de CC que JUCE emula en VST3 (ensucian la automatización).
target_compile_definitions(ZuenaSirena PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)
if(MSVC)
    target_compile_options(ZuenaSirena PRIVATE /utf-8)
endif()

if(ZUENA_BUILD_TESTS)
    add_executable(sirena_tests Tests/EngineTests.cpp Tests/Realtime.cpp)
    target_link_libraries(sirena_tests PRIVATE sirena_core Catch2::Catch2WithMain)
    if(MSVC)
        target_compile_options(sirena_tests PRIVATE /W4 /WX /permissive- /utf-8)
    endif()
    add_test(NAME sirena_dsp COMMAND sirena_tests)
    juce_add_console_app(sirena_qa PRODUCT_NAME "sirena_qa")
    target_sources(sirena_qa PRIVATE Tests/PluginChecks.cpp)
    target_compile_definitions(sirena_qa PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(sirena_qa PRIVATE ZuenaSirena sirena_core juce::juce_audio_processors)
    if(MSVC)
        target_compile_options(sirena_qa PRIVATE /utf-8)
    endif()
    add_test(NAME sirena_vst3 COMMAND sirena_qa host "$<TARGET_GENEX_EVAL:ZuenaSirena_VST3,$<TARGET_PROPERTY:ZuenaSirena_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")
    add_test(NAME sirena_editor COMMAND sirena_qa editor)
    find_program(NODE_EXECUTABLE node)
    if(NODE_EXECUTABLE)
        add_test(NAME sirena_text COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-ui-text.mjs)
        add_test(NAME sirena_core_rules COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-core.mjs)
    endif()
endif()
