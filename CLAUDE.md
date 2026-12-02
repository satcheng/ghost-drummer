@docs/convenciones.md

# deGuevara Drummer

Tipo: **Prototipo**, de código abierto (AGPL-3.0) y para portfolio. Plugin de audio en C++/JUCE 8, no web: no se aplican el stack por defecto, Supabase ni API REST.

Módulos (todos los lleva Darío):
- `Source/analysis/`: análisis de audio y estructura. Sin interfaz, con tests.
- `Source/generator/` y `Source/groove/`: generación de la batería. Sin interfaz, con tests.
- `Source/sampler/`: kit y voces. Se ejecuta en el hilo de audio: nada de memoria nueva ni locks bloqueantes.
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
- Repo público: README y CREDITS en inglés para que lo lea cualquiera; este CLAUDE.md, los comentarios y la interfaz siguen en español.
- Los textos con tildes van con `juce::String::fromUTF8 (...)`: JUCE lee los literales como ASCII.
- En macOS, `userApplicationDataDirectory` es `~/Library`. Los datos van en `Application Support`.
