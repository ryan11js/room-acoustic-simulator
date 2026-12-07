juce_add_console_app(RoomCoreTests PRODUCT_NAME "RoomCoreTests")
target_sources(RoomCoreTests PRIVATE RoomCoreTests.cpp)
target_compile_definitions(RoomCoreTests PRIVATE ${ACOUSTICS_COMMON_DEFS} JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(RoomCoreTests
    PRIVATE
        acoustic_model
        RoomCore
        juce::juce_core
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags)

add_test(NAME RoomCoreTests COMMAND RoomCoreTests)

# Render the test music through every factory preset and seat into <repo>/output (listening check).
if(EXISTS "${CMAKE_SOURCE_DIR}/test_music.mp3")
    add_test(NAME RenderMusicDemos
             COMMAND roomcli demo --music "${CMAKE_SOURCE_DIR}/test_music.mp3" --out "${CMAKE_SOURCE_DIR}/output"
             WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    set_tests_properties(RenderMusicDemos PROPERTIES TIMEOUT 1800)
endif()

# Headless plugin smoke test (links the plugin's shared code).
juce_add_console_app(PluginSmokeTest PRODUCT_NAME "PluginSmokeTest")
target_sources(PluginSmokeTest PRIVATE PluginSmokeTest.cpp)
target_include_directories(PluginSmokeTest PRIVATE "${CMAKE_SOURCE_DIR}/plugin/Source")
target_compile_definitions(PluginSmokeTest PRIVATE ${ACOUSTICS_COMMON_DEFS} JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(PluginSmokeTest
    PRIVATE
        AcousticSpace
        acoustic_ui
        acoustic_model
        RoomCore
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags)
add_test(NAME PluginSmokeTest COMMAND PluginSmokeTest)
