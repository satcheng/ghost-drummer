# deGuevara Drummer

Plugin de instrumento (VST3 + AU) para Ableton: un batería virtual que analiza tu toma y toca adaptándose a ella, como si hubiera un batería detrás.

## Cómo se usa
1. Pon el plugin en una pista MIDI de Ableton.
2. Arrastra al panel la toma, o un bounce de la canción exportado desde el compás 1 (o pulsa «Cargar audio»). El análisis usa el tempo de Ableton.
3. Elige estilo y ajusta Intensidad, Complejidad, Feel, Humanize y Acentos. Pulsa una sección para cambiar su fill y su crash.
4. Dale al play: la batería suena sincronizada. Para editarla, arrastra «Arrastrar MIDI a Ableton» a una pista con un Drum Rack.

Si la toma no empieza en el compás 1, ajusta «Empieza en el compás».

## Qué hace por dentro
- **Análisis** (`Source/analysis/`): ataques por semicorchea (spectral flux, total y graves), energía y croma por compás. Estructura por autosimilitud: novedad de Foote, fronteras cada 4 u 8 compases, etiquetas A/B/C y papel de cada parte (intro, estrofa, estribillo, puente, final).
- **Generador** (`Source/generator/`): compases reales del Groove MIDI Dataset elegidos por estilo, energía y complejidad. Las secciones que se repiten suenan igual. El bombo sigue los acentos graves de la toma, hay crash al entrar y fill al final. Humanize usa el microtiming original del batería.
- **Sampler** (`Source/sampler/`): kit Big Rusty Drums de 12 piezas, 4 capas de velocity, 2 round robins y choke de hi-hat, embebido en el plugin.
- **Licencias** (`Source/licensing/`): claves firmadas con RSA, sin servidor. El modo demo se calla 3 s cada minuto y no exporta MIDI.

## Plan
1. [x] Sampler one-shot
2. [x] Sincronización con el tempo de Ableton
3. [x] Cargar audio y analizar: acentos y energía pintados sobre la onda
4. [x] Generador con grooves del Groove MIDI Dataset, bombo a los acentos e intensidad por energía
5. [x] Estructura (matriz de autosimilitud) y fills
6. [x] Humanize y exportación a MIDI (arrastrar a Ableton)
7. [ ] Agente: indicaciones en lenguaje natural sobre secciones (`Section::intensityOffset`, `fill` y `crash` ya existen para que los dirija)
8. [ ] Venta: tienda (Lemon Squeezy o Paddle) que firme licencias con `LicenseTool` desde un webhook, y web
9. [ ] Kit propio grabado (el de ahora es CC0 y lo puede usar cualquiera)
10. [ ] Windows (VST3)

## Desarrollo

Requisitos: macOS con Xcode, CMake (`brew install cmake`) y JUCE 8 clonado al lado del proyecto:

```bash
git clone --depth 1 --branch 8.0.15 https://github.com/juce-framework/JUCE.git ../JUCE
cmake -B build-dev -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build-dev -j8                     # plugin (se copia a ~/Library/Audio/Plug-Ins) y tests
./build-dev/Tests_artefacts/Release/Tests       # tests
auval -v aumu Dgdr Dgvr                         # validación AU
```

### Probar sin Ableton
`Render` ejecuta el plugin completo: analiza, simula el transporte y escribe `bateria.wav`, `mezcla.wav`, `bateria.mid` y `panel.png`.

```bash
cmake -B build-tools -DDG_BUILD_TOOLS=ON && cmake --build build-tools --target Render -j8
build-tools/Render_artefacts/Release/Render.app/Contents/MacOS/Render toma.wav 110 salida/ [estilo 0-5] [compás]
```

### Recursos (`Resources/`)
Se generan con las herramientas de `tools/` y están en el repo. Solo hace falta regenerarlos si cambian los datos de origen:

```bash
tools/fetch_kit.sh                                                         # samples a tools/data/brd
build-tools/KitBuilder_artefacts/Release/KitBuilder tools/data/brd Resources/kit
# Groove MIDI Dataset (solo MIDI) descomprimido en tools/data/gmd:
# https://storage.googleapis.com/magentadata/datasets/groove/groove-v1.0.0-midionly.zip
build-tools/GrooveBuilder_artefacts/Release/GrooveBuilder tools/data/gmd/groove Resources/grooves.bin
```

### Licencias
- La clave pública está en `Resources/license_public_key.txt`. La privada **no va al repo**: está en `~/.deguevara/license-private.key`. Haz copia en el gestor de contraseñas: si se pierde, las licencias vendidas siguen valiendo, pero no se pueden firmar nuevas sin cambiar la pública.
- Firmar una licencia: `build-tools/LicenseTool_artefacts/Release/LicenseTool sign ~/.deguevara/license-private.key cliente@correo.com`
- `-DDG_BUY_URL=https://...` añade el botón «Comprar licencia».

### Instalador
`scripts/package.sh` genera `dist/deGuevara-Drummer-<versión>.pkg` (universal, VST3 + AU). Para que macOS lo abra en otros ordenadores, el instalador tiene que estar firmado y notarizado con una cuenta de Apple Developer (variables al principio del script).

## Competencia
- **EZdrummer 3, Bandmate** (Toontrack): analiza audio o MIDI, propone grooves de su biblioteca y ajusta el bombo a los transitorios. Trabaja por fragmentos: las secciones se recortan a mano.
- **Logic Pro, Drummer / Session Players**: «Follow» alinea bombo y caja con otra pista. Solo en Logic y configurado región a región.
- **Hueco**: entender la canción completa (estructura y arreglo automáticos), nativo de Ableton y dirigible con texto.

## Créditos
Ver [CREDITS.md](CREDITS.md). Boceto del panel en Claude Design: https://claude.ai/artifact/RsoW2qEPdmYAx3tS42hvWe
