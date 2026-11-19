# deGuevara Drummer

Plugin de instrumento (JUCE/Projucer, VST3 + AU) para Ableton: un batería virtual que analiza tu grabación y toca adaptándose a ella, como si hubiera un batería detrás.

## Decisiones
- **Análisis previo (offline)**: arrastras la toma o un bounce, pulsas «Analizar». Permite anticipar cambios y fills. El modo en vivo por sidechain queda para más adelante.
- **Entrada**: audio. Si hay partes en MIDI, también se pueden analizar.
- **Salida**: MIDI con timing y velocity humanos (no cuantizar en Ableton) + sampler interno multicapa.
- **Capa agéntica**: después del motor (paso 5+). El agente dirige parámetros por sección («más empuje en el último estribillo»); nunca escribe notas él mismo. Todo cambio visible y reversible.

## Plan
1. [x] Sampler one-shot: bombo, caja, hi-hat cerrado/pedal/abierto con choke (Source/)
2. [ ] Sincronización con el tempo de Ableton (AudioPlayHead) + groove fijo
3. [ ] Cargar audio y analizar: onsets (spectral flux) y energía por compás, pintados sobre la onda
4. [ ] Generador: grooves del Groove MIDI Dataset + bombo a los acentos + intensidad por energía
5. [ ] Estructura (matriz de autosimilitud) y fills
6. [ ] Humanize y exportación a MIDI (arrastrar a Ableton)
7. [ ] Agente: indicaciones en lenguaje natural sobre secciones

## Competencia
- **EZdrummer 3 – Bandmate** (Toontrack): analiza audio/MIDI, propone grooves de su biblioteca y ajusta el bombo a los transitorios. Trabaja por fragmentos: las secciones se recortan a mano.
- **Logic Pro – Drummer / Session Players**: «Follow» alinea bombo y caja con otra pista. Solo en Logic, configurado región a región.
- **Hueco**: entender la canción completa (estructura y arreglo automáticos), nativo de Ableton y dirigible con texto.

## Montaje del paso 1 en Projucer
- Proyecto «BateriaVirtual», plantilla Plug-In → Basic.
- Marcar «Plugin is a Synth» y «Plugin MIDI Input». Categoría VST3: Instrument|Drum.
- Sustituir PluginProcessor.h/.cpp, añadir DrumSampler.h y borrar PluginEditor.h/.cpp (usa el editor genérico).
- Samples en ~/Documents/BateriaVirtual/samples/: kick.wav, snare.wav, hihat_closed.wav, hihat_open.wav (hihat_pedal.wav opcional).
- Notas: 36 bombo, 38 caja, 42 HH cerrado, 44 HH pedal, 46 HH abierto.

## Diseño
Boceto del panel en Claude Design: https://claude.ai/artifact/RsoW2qEPdmYAx3tS42hvWe
