cmake_minimum_required(VERSION 3.22)
project(GlueForge VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

# ── JUCE ─────────────────────────────────────────────────────────────
# Diğer Beatolog projelerindeki JUCE klasörünü kullanmak için:
#   cmake -B build -DJUCE_PATH=/yol/JUCE
# Verilmezse JUCE 8.0.4 otomatik indirilir.
set(JUCE_PATH "" CACHE PATH "Yerel JUCE klasörü (boş = indir)")
if(JUCE_PATH)
    add_subdirectory(${JUCE_PATH} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ── Formatlar ────────────────────────────────────────────────────────
set(GF_FORMATS AU VST3 Standalone)

# AAX: Avid AAX SDK gerekir (developer.avid.com, ücretsiz).
#   cmake -B build -DAAX_SDK_PATH=/yol/aax-sdk
set(AAX_SDK_PATH "" CACHE PATH "AAX SDK klasörü (boş = AAX derlenmez)")
if(AAX_SDK_PATH)
    juce_set_aax_sdk_path(${AAX_SDK_PATH})
    list(APPEND GF_FORMATS AAX)
endif()

if(NOT APPLE)
    list(REMOVE_ITEM GF_FORMATS AU)
endif()

juce_add_plugin(GlueForge
    COMPANY_NAME                "Beatolog"
    COMPANY_WEBSITE             ""
    BUNDLE_ID                   com.beatolog.glueforge
    PLUGIN_MANUFACTURER_CODE    Btlg
    PLUGIN_CODE                 GlFg
    PRODUCT_NAME                "Glue-Forge"
    DESCRIPTION                 "Mastering Bus Compressor"
    FORMATS                     ${GF_FORMATS}
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     TRUE
    AU_MAIN_TYPE                kAudioUnitType_Effect
    VST3_CATEGORIES             Fx Dynamics
    AAX_CATEGORY                AAX_ePlugInCategory_Dynamics
    HARDENED_RUNTIME_ENABLED    TRUE)

juce_add_binary_data(GlueForgeAssets SOURCES
    Resources/fonts/BarlowCondensed-SemiBold.ttf
    Resources/fonts/BarlowCondensed-Bold.ttf
    Resources/fonts/Cinzel-Variable.ttf)

target_sources(GlueForge PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/PresetManager.cpp
    Source/ui/GlueUI.cpp
    Source/ui/TopStrip.cpp)

target_include_directories(GlueForge PRIVATE Source)

target_compile_definitions(GlueForge PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(GlueForge
    PRIVATE
        GlueForgeAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ── CLAP (Bitwig, Reaper, …) – clap-juce-extensions ile. Kapatmak için: -DGF_CLAP=OFF
option(GF_CLAP "CLAP formatını da derle" ON)
if(GF_CLAP)
    include(FetchContent)
    FetchContent_Declare(clap_juce_extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG main
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(clap_juce_extensions)
    clap_juce_extensions_plugin(TARGET GlueForge
        CLAP_ID "com.beatolog.glueforge"
        CLAP_FEATURES audio-effect compressor mastering stereo mono)
endif()

# ── DSP testleri (JUCE'siz) ──────────────────────────────────────────
option(GF_BUILD_TESTS "DSP birim testlerini derle" ON)
if(GF_BUILD_TESTS)
    add_executable(GlueCoreTests tests/test_core.cpp)
    target_include_directories(GlueCoreTests PRIVATE Source)
    enable_testing()
    add_test(NAME GlueCoreTests COMMAND GlueCoreTests)
endif()

# ── Host testi: derlenmiş VST3'ü yükleyip uçtan uca dener (isteğe bağlı) ──
option(GF_BUILD_HOST_TEST "VST3 host testini derle" OFF)
if(GF_BUILD_HOST_TEST)
    juce_add_console_app(GlueForgeHostTest PRODUCT_NAME "GlueForgeHostTest")
    target_sources(GlueForgeHostTest PRIVATE tests/host_test.cpp)
    target_compile_definitions(GlueForgeHostTest PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(GlueForgeHostTest PRIVATE juce::juce_audio_processors juce::juce_gui_basics
        PUBLIC juce::juce_recommended_config_flags)
endif()

# ── Arayüz görüntüsü (geliştirme aracı) ──
option(GF_BUILD_SNAPSHOT "Geliştirme araçları: editör PNG görüntüsü + işlemci testleri" OFF)
if(GF_BUILD_SNAPSHOT)
    juce_add_console_app(GlueForgeSnapshot PRODUCT_NAME "GlueForgeSnapshot")
    target_sources(GlueForgeSnapshot PRIVATE tests/snapshot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/PresetManager.cpp Source/ui/GlueUI.cpp Source/ui/TopStrip.cpp)
    target_include_directories(GlueForgeSnapshot PRIVATE Source)
    target_compile_definitions(GlueForgeSnapshot PRIVATE JucePlugin_Name="Glue-Forge" JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(GlueForgeSnapshot PRIVATE GlueForgeAssets juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags)

    juce_add_console_app(GlueForgeRobustness PRODUCT_NAME "GlueForgeRobustness")
    target_sources(GlueForgeRobustness PRIVATE tests/robustness_test.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/PresetManager.cpp Source/ui/GlueUI.cpp Source/ui/TopStrip.cpp)
    target_include_directories(GlueForgeRobustness PRIVATE Source)
    target_compile_definitions(GlueForgeRobustness PRIVATE JucePlugin_Name="Glue-Forge" JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(GlueForgeRobustness PRIVATE GlueForgeAssets juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags)

    juce_add_console_app(GlueForgePromo PRODUCT_NAME "GlueForgePromo")
    target_sources(GlueForgePromo PRIVATE tools/promo/promo.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/PresetManager.cpp Source/ui/GlueUI.cpp Source/ui/TopStrip.cpp)
    target_include_directories(GlueForgePromo PRIVATE Source)
    target_compile_definitions(GlueForgePromo PRIVATE JucePlugin_Name="Glue-Forge" JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(GlueForgePromo PRIVATE GlueForgeAssets juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags)

    juce_add_console_app(GlueForgeBench PRODUCT_NAME "GlueForgeBench")
    target_sources(GlueForgeBench PRIVATE tests/bench.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/PresetManager.cpp Source/ui/GlueUI.cpp Source/ui/TopStrip.cpp)
    target_include_directories(GlueForgeBench PRIVATE Source)
    target_compile_definitions(GlueForgeBench PRIVATE JucePlugin_Name="Glue-Forge" JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(GlueForgeBench PRIVATE GlueForgeAssets juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

    juce_add_console_app(GlueForgeProcessorTest PRODUCT_NAME "GlueForgeProcessorTest")
    target_sources(GlueForgeProcessorTest PRIVATE tests/processor_test.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/PresetManager.cpp Source/ui/GlueUI.cpp Source/ui/TopStrip.cpp)
    target_include_directories(GlueForgeProcessorTest PRIVATE Source)
    target_compile_definitions(GlueForgeProcessorTest PRIVATE JucePlugin_Name="Glue-Forge" JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(GlueForgeProcessorTest PRIVATE GlueForgeAssets juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags)
endif()
