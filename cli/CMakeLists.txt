juce_add_console_app(OtkrivanjeCli
    PRODUCT_NAME "otkrivanje-cli"
    COMPANY_NAME "Voyager Square"
    BUNDLE_ID com.voyagersquare.otkrivanje.cli)

target_sources(OtkrivanjeCli PRIVATE
    Main.cpp
    ${CMAKE_SOURCE_DIR}/plugin/Source/AudioLoader.cpp
    ${CMAKE_SOURCE_DIR}/plugin/Source/MediaFoundationDecoder.cpp)

target_include_directories(OtkrivanjeCli PRIVATE ${CMAKE_SOURCE_DIR}/plugin/Source)

target_compile_definitions(OtkrivanjeCli PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    JUCE_USE_WINDOWS_MEDIA_FORMAT=1)

target_link_libraries(OtkrivanjeCli PRIVATE
    otk_core
    juce::juce_audio_formats
    juce::juce_core
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)


if (WIN32)
    target_link_libraries(OtkrivanjeCli PRIVATE mfplat mfreadwrite mfuuid ole32 propsys)
endif()
