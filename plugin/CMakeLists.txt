# The Zwerven plugin wrapper: what Logic sees (an AU MIDI effect, type aumi), the controls and the panel.
# The random section, transport and note handling live in ../engine.
#
# The identifiers below were chosen once, for the first build, and must never change (Logic finds saved projects'
# plugins by them). Plugin code Zwrv is used by no other particledots plugin (all 66 repos checked on 2026-12-10);
# Pdot is the shared particledots manufacturer code, so the pair is unique. Declared as a MIDI effect the same way
# as Continuo and TrigMatrix.

juce_add_plugin(Zwerven
    COMPANY_NAME                "particledots"
    BUNDLE_ID                   com.particledots.zwerven
    PLUGIN_MANUFACTURER_CODE    Pdot
    PLUGIN_CODE                 Zwrv
    FORMATS                     AU VST3
    PRODUCT_NAME                "Zwerven"
    PLUGIN_NAME                 "Zwerven"
    DESCRIPTION                 "Random gates and notes MIDI effect (ported from open-source firmware; not affiliated)"
    IS_SYNTH                    FALSE
    IS_MIDI_EFFECT              TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           TRUE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx
    AU_MAIN_TYPE                kAudioUnitType_MIDIProcessor
)

target_sources(Zwerven PRIVATE
    Source/Parameters.h
    Source/Parameters.cpp
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/Controls.h
    Source/Controls.cpp
    Source/Style.h
)

target_compile_definitions(Zwerven PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(Zwerven
    PRIVATE
        zwerven_engine
        ZwervenFonts
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
