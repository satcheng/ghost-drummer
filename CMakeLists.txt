cmake_minimum_required(VERSION 3.22)
project(DeGuevaraDrummer VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

# JUCE se clona al lado del proyecto (ver README)
set(JUCE_DIR "${CMAKE_SOURCE_DIR}/../JUCE" CACHE PATH "Ruta a JUCE 8")
add_subdirectory(${JUCE_DIR} juce)

juce_add_plugin(DeGuevaraDrummer
    COMPANY_NAME "deGuevara"
    PRODUCT_NAME "deGuevara Drummer"
    BUNDLE_ID "com.deguevara.drummer"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    PLUGIN_MANUFACTURER_CODE Dgvr
    PLUGIN_CODE Dgdr
    FORMATS VST3 AU Standalone
    VST3_CATEGORIES Instrument Drum
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD TRUE)

# Licencias: la clave pública va en el repo; la privada, nunca (ver tools/LicenseTool.cpp)
set(LICENSE_KEY_FILE "${CMAKE_SOURCE_DIR}/Resources/license_public_key.txt")
if(EXISTS ${LICENSE_KEY_FILE})
    file(READ ${LICENSE_KEY_FILE} DG_LICENSE_PUBLIC_KEY)
    string(STRIP "${DG_LICENSE_PUBLIC_KEY}" DG_LICENSE_PUBLIC_KEY)
else()
    set(DG_LICENSE_PUBLIC_KEY "")
endif()
set(DG_AGENT_URL "https://deguevara-drummer-api.vercel.app" CACHE STRING "Servicio del batería conversacional (repo deguevara-drummer-api): cobra el saldo y llama a Claude")
set(DG_BUY_URL "" CACHE STRING "Página de compra que abre el botón «Comprar licencia» (vacío: sin botón)")

# Lógica sin interfaz: la comparten el plugin y los tests
set(CORE_SOURCES
    Source/analysis/AudioAnalyzer.cpp
    Source/analysis/Structure.cpp
    Source/generator/Generator.cpp
    Source/agent/DrummerAgent.cpp)

# Kit y biblioteca de grooves embebidos en el plugin
file(GLOB KIT_SAMPLES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/Resources/kit/*.flac")
juce_add_binary_data(DrummerData SOURCES ${KIT_SAMPLES} Resources/grooves.bin)

target_sources(DeGuevaraDrummer PRIVATE
    ${CORE_SOURCES}
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ui/SongView.cpp
    Source/ui/AgentPanel.cpp)

target_include_directories(DeGuevaraDrummer PRIVATE Source)

target_compile_definitions(DeGuevaraDrummer PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    DG_LICENSE_PUBLIC_KEY="${DG_LICENSE_PUBLIC_KEY}"
    DG_BUY_URL="${DG_BUY_URL}"
    DG_AGENT_URL="${DG_AGENT_URL}")

target_link_libraries(DeGuevaraDrummer
    PRIVATE
        DrummerData
        juce::juce_cryptography
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Herramientas que generan Resources/ a partir de los datos originales (ver README)
option(DG_BUILD_TOOLS "Compilar KitBuilder y GrooveBuilder" OFF)
if(DG_BUILD_TOOLS)
    juce_add_console_app(KitBuilder PRODUCT_NAME "KitBuilder")
    target_sources(KitBuilder PRIVATE tools/KitBuilder.cpp)
    target_include_directories(KitBuilder PRIVATE Source)
    target_compile_definitions(KitBuilder PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(KitBuilder PRIVATE juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)

    juce_add_console_app(GrooveBuilder PRODUCT_NAME "GrooveBuilder")
    target_sources(GrooveBuilder PRIVATE tools/GrooveBuilder.cpp)
    target_include_directories(GrooveBuilder PRIVATE Source)
    target_compile_definitions(GrooveBuilder PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(GrooveBuilder PRIVATE juce::juce_audio_basics PUBLIC juce::juce_recommended_config_flags)

    juce_add_console_app(LicenseTool PRODUCT_NAME "LicenseTool")
    target_sources(LicenseTool PRIVATE tools/LicenseTool.cpp)
    target_include_directories(LicenseTool PRIVATE Source)
    target_compile_definitions(LicenseTool PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
                                                   DG_LICENSE_PUBLIC_KEY="${DG_LICENSE_PUBLIC_KEY}")
    target_link_libraries(LicenseTool PRIVATE juce::juce_cryptography PUBLIC juce::juce_recommended_config_flags)
endif()

# Tests: ctest o ./build/Tests_artefacts/<config>/Tests
enable_testing()
juce_add_console_app(Tests PRODUCT_NAME "Tests")
target_sources(Tests PRIVATE
    ${CORE_SOURCES}
    Tests/TestMain.cpp
    Tests/AnalysisTests.cpp
    Tests/GeneratorTests.cpp
    Tests/LicenseTests.cpp
    Tests/SamplerTests.cpp
    Tests/MixTests.cpp
    Tests/AgentTests.cpp)
target_include_directories(Tests PRIVATE Source Tests)
target_compile_definitions(Tests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    DG_RESOURCES_DIR="${CMAKE_SOURCE_DIR}/Resources"
    DG_LICENSE_PUBLIC_KEY="${DG_LICENSE_PUBLIC_KEY}")
target_link_libraries(Tests PRIVATE juce::juce_audio_formats juce::juce_dsp juce::juce_cryptography
                            PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
add_test(NAME Tests COMMAND Tests)

# Render: el plugin completo sin DAW (análisis + reproducción + captura del panel)
if(DG_BUILD_TOOLS)
    juce_add_gui_app(Render PRODUCT_NAME "Render")
    target_sources(Render PRIVATE
        ${CORE_SOURCES}
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/ui/SongView.cpp
        Source/ui/AgentPanel.cpp
        tools/Render.cpp)
    target_include_directories(Render PRIVATE Source)
    target_compile_definitions(Render PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JucePlugin_Name="deGuevara Drummer"
        JucePlugin_VersionString="${PROJECT_VERSION}"
        JUCE_MODAL_LOOPS_PERMITTED=1
        DG_LICENSE_PUBLIC_KEY="${DG_LICENSE_PUBLIC_KEY}"
        DG_BUY_URL="${DG_BUY_URL}"
    DG_AGENT_URL="${DG_AGENT_URL}")
    target_link_libraries(Render PRIVATE DrummerData juce::juce_cryptography juce::juce_audio_utils juce::juce_dsp
                                 PUBLIC juce::juce_recommended_config_flags)
endif()
