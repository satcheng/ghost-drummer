@docs/convenciones.md

# Ghost Drummer

Tipo: **Prototipo**, de código abierto (AGPL-3.0) y para portfolio. Plugin de audio en C++/JUCE 8, no web: no se aplican el stack por defecto, Supabase ni API REST.

Módulos (todos los lleva Darío):
- `Source/analysis/`: análisis de audio y estructura. Sin interfaz, con tests.
- `Source/generator/` y `Source/groove/`: generación de la batería. Sin interfaz, con tests.
- `Source/sampler/`: kit y voces. Se ejecuta en el hilo de audio: nada de memoria nueva ni locks bloqueantes.
- `Source/listen/`: lo que entra por el sidechain mientras suena Ableton (`TakeRecorder`). El procesador lo analiza al parar si hay compases nuevos.
- `Source/control/`: lo que el MCP puede consultar y cambiar del batería, y el puente para llamarlo desde otro hilo. El procesador lo implementa en `PluginControls.cpp`.
- `Source/mcp/`: el protocolo MCP (`McpServer`, sin E/S, con tests), el socket Unix del plugin (`LocalSocket`) y `ghost-drummer-mcp` (`main.cpp`), que lanza el agente. Lo que llega del agente se valida como entrada no fiable.
- `Source/ui/` y `Source/PluginEditor.*`: interfaz mínima (estado, canción, estilo y arrastrar MIDI). El resto se controla con los parámetros del plugin o desde un agente por MCP. El plugin no llama a ninguna API ni guarda claves.

Comandos:
- Compilar y tests: `cmake -B build-dev -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release && cmake --build build-dev -j8 && ./build-dev/Tests_artefacts/Release/Tests`
- Validar el AU: `auval -v aumu Dgdr Dgvr`
- Probar sin DAW: herramienta `Render` (ver README). Con `DG_LISTEN=1` la toma entra por el sidechain; con `DG_MCP_WAIT=20` se queda abierto para probar `ghost-drummer-mcp`. Rendimiento: `DG_AUDIO_BENCH=1` mide el coste de audio (48 kHz, buffers de 64 a 512, sonando y parado; `DG_ROOM=0` con la sala a 0) y `DG_BENCH=1` el de la interfaz.
- Instalador: `scripts/package.sh`

Antes de dar algo por terminado: compila sin avisos, pasan los tests y pasa `auval`.

CI (`.github/workflows/ci.yml`): todo en Linux (compilación con VST3 y Standalone, tests, traducciones y sanitizers), una sola ejecución por cambio, en su PR a `develop`. No corre al fusionar ni en el PR de `develop` a `main`. El AU y `auval` solo existen en macOS: se comprueban en local antes de abrir cada PR. Mientras el repo sea privado, cada minuto de macOS en Actions gasta 10 veces lo que uno de Linux: no añadir trabajos de macOS ni disparadores sin calcular lo que cuestan y preguntar.

Notas:
- Repo público: README, CREDITS e interfaz en inglés para que lo use cualquiera; este CLAUDE.md y los comentarios siguen en español.
- Textos de la interfaz: en inglés con `i18n::tr (...)` y su traducción en `Source/i18n/Spanish.cpp`. `scripts/check_translations.py` (también en la CI) avisa si falta alguna. Lo que lee un agente (`describeSong`, errores de los controles) va en inglés y sin traducir.
- Los literales con tildes o signos van con `juce::String::fromUTF8 (...)` (JUCE lee los literales como ASCII); `i18n::tr` ya los lee como UTF-8.
- En macOS, `userApplicationDataDirectory` es `~/Library`. Los datos van en `Application Support`.
