@docs/convenciones.md

# deGuevara Drummer

Tipo: **Prototipo**, de código abierto (AGPL-3.0) y para portfolio. Plugin de audio en C++/JUCE 8, no web: no se aplican el stack por defecto, Supabase ni API REST.

Módulos (todos los lleva Darío):
- `Source/analysis/`: análisis de audio y estructura. Sin interfaz, con tests.
- `Source/generator/` y `Source/groove/`: generación de la batería. Sin interfaz, con tests.
- `Source/sampler/`: kit y voces. Se ejecuta en el hilo de audio: nada de memoria nueva ni locks bloqueantes.
- `Source/listen/`: lo que entra por el sidechain mientras suena Ableton (`TakeRecorder`). El procesador lo analiza al parar si hay compases nuevos.
- `Source/control/`: lo que el chat (y el futuro MCP) pueden consultar y cambiar del batería, y el puente para llamarlo desde otro hilo. El procesador lo implementa en `PluginControls.cpp`.
- `Source/agent/` y `Source/ui/AgentPanel.*`: el batería con el que se habla (API de Anthropic con la clave del usuario). La sesión (`agent/Session`) guarda el chat, la clave y el gasto; el procesador no sabe nada del chat.
- `Source/ui/` y `Source/PluginEditor.*`: interfaz.

Comandos:
- Compilar y tests: `cmake -B build-dev -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release && cmake --build build-dev -j8 && ./build-dev/Tests_artefacts/Release/Tests`
- Validar el AU: `auval -v aumu Dgdr Dgvr`
- Probar sin DAW: herramienta `Render` (ver README)
- Instalador: `scripts/package.sh`

Antes de dar algo por terminado: compila sin avisos, pasan los tests y pasa `auval`.

Notas:
- Repo público: README, CREDITS e interfaz en inglés para que lo use cualquiera; este CLAUDE.md y los comentarios siguen en español.
- Textos de la interfaz: en inglés con `i18n::tr (...)` y su traducción en `Source/i18n/Spanish.cpp`. `scripts/check_translations.py` (también en la CI) avisa si falta alguna. Lo que lee el modelo (prompt, herramientas, `describeSong`) va en inglés y sin traducir.
- Los literales con tildes o signos van con `juce::String::fromUTF8 (...)` (JUCE lee los literales como ASCII); `i18n::tr` ya los lee como UTF-8.
- En macOS, `userApplicationDataDirectory` es `~/Library`. Los datos van en `Application Support`.
