juce_add_plugin(Otkrivanje
    COMPANY_NAME "Voyager Square"
    PRODUCT_NAME "Otkrivanje"
    VERSION ${PROJECT_VERSION}
    BUNDLE_ID com.voyagersquare.otkrivanje
    PLUGIN_MANUFACTURER_CODE Vysq
    PLUGIN_CODE Otk1
    FORMATS VST3 Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Analyzer
    DESCRIPTION "Detekcija tonaliteta i tempa (key & BPM)")

target_sources(Otkrivanje PRIVATE
    Source/AnalysisEngine.cpp
    Source/AudioLoader.cpp
    Source/MediaFoundationDecoder.cpp
    Source/PluginEditor.cpp
    Source/PluginProcessor.cpp
    Source/PreviewPlayer.cpp)

# Grafika sučelja (renderirana u Blenderu: design/blender/make_ui_assets.py) i fontovi Inter (SIL OFL 1.1)
juce_add_binary_data(OtkrivanjeAssets
    HEADER_NAME OtkAssets.h
    NAMESPACE OtkAssets
    SOURCES
        Resources/ui/display_bg.png
        Resources/ui/toolbar_bg.png
        Resources/ui/bottombar_bg.png
        Resources/ui/btn_play_off.png
        Resources/ui/btn_play_on.png
        Resources/ui/btn_stop_off.png
        Resources/ui/btn_stop_on.png
        Resources/ui/btn_off.png
        Resources/ui/btn_on.png
        Resources/ui/logo.png
        Resources/fonts/Inter-Regular.otf
        Resources/fonts/Inter-SemiBold.otf
        Resources/fonts/InterDisplay-Light.otf)
set_target_properties(OtkrivanjeAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_compile_definitions(Otkrivanje PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    JUCE_USE_WINDOWS_MEDIA_FORMAT=1
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Otkrivanje
    PRIVATE
        otk_core
        OtkrivanjeAssets
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)


if (WIN32)
    target_link_libraries(Otkrivanje PRIVATE mfplat mfreadwrite mfuuid ole32 propsys)
endif()
