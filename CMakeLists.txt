cmake_minimum_required(VERSION 3.22)
project(GhostDrummer VERSION 0.2.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

# JUCE se clona al lado del proyecto (ver README)
set(JUCE_DIR "${CMAKE_SOURCE_DIR}/../JUCE" CACHE PATH "Ruta a JUCE 8")
add_subdirectory(${JUCE_DIR} juce)

# Al compilar, copiar el plugin y el puente MCP a la carpeta del usuario para probarlos en el DAW.
# scripts/package.sh lo apaga: el instalador pone su propia copia en /Library
option(DG_COPY_AFTER_BUILD "Copiar el plugin y ghost-drummer-mcp a ~/Library al compilar" ON)

juce_add_plugin(GhostDrummer
    COMPANY_NAME "Ghost Drummer"
    PRODUCT_NAME "Ghost Drummer"
    BUNDLE_ID "com.deguevara.drummer"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    # Códigos y BUNDLE_ID del nombre anterior (deGuevara Drummer): no cambiarlos, Ableton reconoce
    # el plugin por ellos y los proyectos guardados seguirían buscándolo
    PLUGIN_MANUFACTURER_CODE Dgvr
    PLUGIN_CODE Dgdr
    FORMATS VST3 AU Standalone
    VST3_CATEGORIES Instrument Drum
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD ${DG_COPY_AFTER_BUILD})

# Lógica sin interfaz: la comparten el plugin y los tests
set(CORE_SOURCES
    Source/analysis/AudioAnalyzer.cpp
    Source/analysis/AudioFile.cpp
    Source/analysis/Structure.cpp
    Source/generator/Generator.cpp
    Source/groove/Pattern.cpp
    Source/listen/TakeRecorder.cpp
    Source/i18n/Strings.cpp
    Source/i18n/Spanish.cpp
    Source/control/Controls.cpp
    Source/mcp/McpServer.cpp
    Source/mcp/LocalSocket.cpp
    Source/connect/AgentConfig.cpp)

# Kit y biblioteca de grooves embebidos en el plugin
file(GLOB KIT_SAMPLES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/Resources/kit/*.flac")
juce_add_binary_data(DrummerData SOURCES ${KIT_SAMPLES} Resources/grooves.bin)

target_sources(GhostDrummer PRIVATE
    ${CORE_SOURCES}
    Source/PluginProcessor.cpp
    Source/PluginControls.cpp
    Source/PluginEditor.cpp
    Source/ui/SongView.cpp)

target_include_directories(GhostDrummer PRIVATE Source)

target_compile_definitions(GhostDrummer PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(GhostDrummer
    PRIVATE
        DrummerData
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
endif()

# Tests: ctest o ./build/Tests_artefacts/<config>/Tests
enable_testing()
juce_add_console_app(Tests PRODUCT_NAME "Tests")
target_sources(Tests PRIVATE
    ${CORE_SOURCES}
    Tests/TestMain.cpp
    Tests/AnalysisTests.cpp
    Tests/AudioFileTests.cpp
    Tests/GeneratorTests.cpp
    Tests/SamplerTests.cpp
    Tests/MixTests.cpp
    Tests/ControlTests.cpp
    Tests/I18nTests.cpp
    Tests/RecorderTests.cpp
    Tests/McpTests.cpp
    Tests/EditTests.cpp
    Tests/ConnectTests.cpp
    Tests/PatternTests.cpp)
target_include_directories(Tests PRIVATE Source Tests)
target_compile_definitions(Tests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    DG_RESOURCES_DIR="${CMAKE_SOURCE_DIR}/Resources"
    JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(Tests PRIVATE juce::juce_audio_formats juce::juce_dsp juce::juce_events
                            PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
add_test(NAME Tests COMMAND Tests)

# ghost-drummer-mcp: el servidor MCP que lanza el agente y habla con el plugin por su socket local
juce_add_console_app(ghost-drummer-mcp PRODUCT_NAME "ghost-drummer-mcp")
target_sources(ghost-drummer-mcp PRIVATE Source/mcp/main.cpp Source/mcp/McpServer.cpp Source/mcp/LocalSocket.cpp)
target_include_directories(ghost-drummer-mcp PRIVATE Source)
target_compile_definitions(ghost-drummer-mcp PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(ghost-drummer-mcp PRIVATE juce::juce_core juce::juce_events
                                    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
# Como el plugin, se copia al compilar a una ruta fija, la que se da al agente
if(APPLE AND DG_COPY_AFTER_BUILD)
    set(DG_MCP_INSTALL "$ENV{HOME}/Library/Application Support/Ghost Drummer/bin")
    add_custom_command(TARGET ghost-drummer-mcp POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${DG_MCP_INSTALL}"
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:ghost-drummer-mcp>" "${DG_MCP_INSTALL}/ghost-drummer-mcp")
endif()

# Render: el plugin completo sin DAW (análisis + reproducción + captura del panel)
if(DG_BUILD_TOOLS)
    juce_add_gui_app(Render PRODUCT_NAME "Render")
    target_sources(Render PRIVATE
        ${CORE_SOURCES}
        Source/PluginProcessor.cpp
        Source/PluginControls.cpp
        Source/PluginEditor.cpp
        Source/ui/SongView.cpp
        tools/Render.cpp)
    target_include_directories(Render PRIVATE Source)
    target_compile_definitions(Render PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JucePlugin_Name="Ghost Drummer"
        JucePlugin_VersionString="${PROJECT_VERSION}"
        JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(Render PRIVATE DrummerData juce::juce_audio_utils juce::juce_dsp
                                 PUBLIC juce::juce_recommended_config_flags)
endif()
