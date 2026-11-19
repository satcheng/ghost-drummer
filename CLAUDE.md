@docs/convenciones.md

# deGuevara Drummer

Tipo: **Prototipo** (camino de producto). Plugin de audio en C++/JUCE 8, no web: no se aplican el stack por defecto, Supabase ni API REST.

Módulos (todos los lleva Darío):
- `Source/analysis/`: análisis de audio y estructura. Sin interfaz, con tests.
- `Source/generator/` y `Source/groove/`: generación de la batería. Sin interfaz, con tests.
- `Source/sampler/`: kit y voces. Se ejecuta en el hilo de audio: nada de memoria nueva ni locks bloqueantes.
- `Source/licensing/`: licencias firmadas. La clave privada nunca va al repo.
- `Source/ui/` y `Source/PluginEditor.*`: interfaz, según el boceto de Claude Design (ver README).

Comandos:
- Compilar y tests: `cmake -B build-dev -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release && cmake --build build-dev -j8 && ./build-dev/Tests_artefacts/Release/Tests`
- Validar el AU: `auval -v aumu Dgdr Dgvr`
- Probar sin DAW: herramienta `Render` (ver README)
- Instalador: `scripts/package.sh`

Antes de dar algo por terminado: compila sin avisos, pasan los tests y pasa `auval`.

Notas:
- Los textos con tildes van con `juce::String::fromUTF8 (...)`: JUCE lee los literales como ASCII.
- En macOS, `userApplicationDataDirectory` es `~/Library`. Los datos van en `Application Support`.
