juce_add_plugin(AcousticSpace
    COMPANY_NAME "Prototype Audio"
    BUNDLE_ID "com.prototypeaudio.acousticspace"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Rpot
    PLUGIN_CODE AcSp
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx Reverb Spatial
    PRODUCT_NAME "Acoustic Space")

target_sources(AcousticSpace
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/RoomEngine.cpp)

target_include_directories(AcousticSpace PRIVATE Source)
target_compile_definitions(AcousticSpace PUBLIC ${ACOUSTICS_COMMON_DEFS})

target_link_libraries(AcousticSpace
    PRIVATE
        acoustic_ui
        acoustic_model
        RoomCore
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
