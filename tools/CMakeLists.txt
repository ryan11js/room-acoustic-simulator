juce_add_console_app(roomcli PRODUCT_NAME "roomcli")
target_sources(roomcli PRIVATE roomcli.cpp DemoFigures.cpp Measurement.cpp)
target_compile_definitions(roomcli PRIVATE ${ACOUSTICS_COMMON_DEFS} JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(roomcli
    PRIVATE
        acoustic_model
        acoustic_ui
        RoomCore
        juce::juce_core
        juce::juce_audio_formats
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
