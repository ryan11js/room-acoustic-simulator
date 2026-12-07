juce_add_gui_app(AcousticSpaceDesigner
    PRODUCT_NAME "Acoustic Space Designer"
    COMPANY_NAME "Prototype Audio")

target_sources(AcousticSpaceDesigner
    PRIVATE
        Source/Main.cpp
        Source/MainComponent.cpp
        Source/Inspector.cpp
        Source/MaterialsPanel.cpp
        Source/AnalysisPanel.cpp
        Source/AuditionPanel.cpp)

target_include_directories(AcousticSpaceDesigner PRIVATE Source)
target_compile_definitions(AcousticSpaceDesigner PRIVATE ${ACOUSTICS_COMMON_DEFS} JUCE_APPLICATION_NAME_STRING="Acoustic Space Designer"
    JUCE_APPLICATION_VERSION_STRING="0.1.0")

target_link_libraries(AcousticSpaceDesigner
    PRIVATE
        acoustic_ui
        acoustic_model
        RoomCore
        juce::juce_audio_utils
        juce::juce_audio_devices
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
