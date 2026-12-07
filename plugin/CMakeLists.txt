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
    ICON_BIG Resources/ui/app_icon.png
    ICON_SMALL Resources/ui/logo.png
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

# Samostalni program: vlastiti prozor (bez gumba "Options", crna naslovna traka, gumb "Postavke" u sučelju)
target_sources(Otkrivanje_Standalone PRIVATE Source/StandaloneApp.cpp)
target_compile_definitions(Otkrivanje_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
target_link_libraries(Otkrivanje_Standalone PRIVATE OtkrivanjeAssets)

# ASIO (samo Windows, samostalni program; u DAW-u zvuk vodi DAW).
# Potreban je Steinberg ASIO SDK: zadaj OTK_ASIO_SDK_DIR (mapa koja sadrži common/iasiodrv.h)
# ili ga CMake pokušava preuzeti sa Steinbergove stranice.
if (WIN32)
    option(OTK_USE_ASIO "Podrška za ASIO upravljačke programe u samostalnom programu" ON)
    set(OTK_ASIO_SDK_DIR "" CACHE PATH "Mapa ASIO SDK-a (sadrži common/iasiodrv.h)")
    set(OTK_ASIO_SDK_URL "https://download.steinberg.net/sdk_downloads/asiosdk_2.3.3_2019-06-14.zip"
        CACHE STRING "Adresa za preuzimanje ASIO SDK-a")

    if (OTK_USE_ASIO AND NOT OTK_ASIO_SDK_DIR)
        set(_asio_zip "${CMAKE_BINARY_DIR}/asiosdk.zip")
        set(_asio_dir "${CMAKE_BINARY_DIR}/asiosdk")
        if (NOT EXISTS "${_asio_dir}")
            file(DOWNLOAD "${OTK_ASIO_SDK_URL}" "${_asio_zip}" STATUS _asio_status TLS_VERIFY ON)
            list(GET _asio_status 0 _asio_code)
            if (_asio_code EQUAL 0)
                file(ARCHIVE_EXTRACT INPUT "${_asio_zip}" DESTINATION "${_asio_dir}")
            else()
                message(WARNING "ASIO SDK nije preuzet (${_asio_status}).")
            endif()
        endif()
        file(GLOB_RECURSE _asio_header "${_asio_dir}/*/common/iasiodrv.h" "${_asio_dir}/common/iasiodrv.h")
        if (_asio_header)
            list(GET _asio_header 0 _asio_header)
            get_filename_component(_asio_common "${_asio_header}" DIRECTORY)
            get_filename_component(OTK_ASIO_SDK_DIR "${_asio_common}" DIRECTORY)
        endif()
    endif()

    if (OTK_USE_ASIO AND EXISTS "${OTK_ASIO_SDK_DIR}/common/iasiodrv.h")
        message(STATUS "ASIO: uključen (${OTK_ASIO_SDK_DIR})")
        target_compile_definitions(Otkrivanje PUBLIC JUCE_ASIO=1)
        target_include_directories(Otkrivanje PRIVATE "${OTK_ASIO_SDK_DIR}/common")
    elseif (OTK_USE_ASIO)
        message(WARNING "ASIO: ASIO SDK nije pronađen, program se gradi bez ASIO podrške.")
    endif()
endif()
