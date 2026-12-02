# deGuevara Drummer

A virtual drummer for Ableton Live that listens to your song and plays along to it.

Drop in a take (or a bounce of the whole song) and the plugin analyses it: where the accents fall, how the energy moves, and how the song is built (intro, verse, chorus, bridge, outro). Then it plays a drum part that follows the take: the kick locks to the low-end accents, repeated sections sound the same, fills and crashes land at the section changes, and the feel comes from real drummers.

VST3 + AU instrument for macOS, built in C++ with JUCE 8.

The interface is in English, or in Spanish when the system language is Spanish.

## How to use it
1. Put the plugin on a MIDI track in Ableton.
2. In the plugin's **Sidechain** selector, pick the track with your take (or the master). Play the song from bar 1: the plugin listens, and when you stop it analyses what it heard at Ableton's tempo. Playing only part of the song again doesn't throw away your changes; new bars or a new tempo trigger a new analysis.
   You can also drag an audio file onto the panel, or click **Load audio**.
3. Pick a style and set Intensity, Complexity, Feel, Humanize and Accents. Click a section to toggle its fill and crash.
4. Press play: the drums play in sync. To edit them, drag **Drag MIDI to Ableton** onto a track with a Drum Rack.

If the take doesn't start at bar 1, set **Starts at bar**.

### Talk to the drummer
**Talk to the drummer** opens a chat where you can ask for changes the way you would ask a drummer: *"calmer in the bridge"*, *"no fill before the chorus"*. It uses Claude through the Anthropic API with your own API key, which is stored only on your machine. The drummer acts through the same controls as the interface: style, global parameters, and per-section intensity, fill and crash.

## How it works
- **Analysis** (`Source/analysis/`): onsets per sixteenth note (spectral flux, full band and low end), plus energy and chroma per bar. Structure comes from a self-similarity matrix: Foote novelty, boundaries every 4 or 8 bars, A/B/C labels and a role for each part (intro, verse, chorus, bridge, outro).
- **Generator** (`Source/generator/`, `Source/groove/`): real bars from the Groove MIDI Dataset, chosen by style, energy and complexity. Repeated sections play the same groove, the kick follows the take's low-end accents, and each section gets a crash on entry and a fill at the end. Humanize reuses the original drummer's microtiming.
- **Sampler** (`Source/sampler/`): a 12-piece kit (Big Rusty Drums) with velocity layers, round robins and hi-hat choke, embedded in the plugin. It runs on the audio thread, so it never allocates or blocks.
- **Mix** (`Source/mix/`): EQ, parallel compression and a convolution room.
- **Control API** (`Source/control/`): the operations the chat (and the upcoming MCP server) can call: describe the song, set the style, a global setting or a section. A bridge runs each call on the message thread and disconnects when the plugin closes.
- **Drummer agent** (`Source/agent/`): Claude API client with strict tools on top of the control API. Tool inputs are validated as untrusted, and only the last 12 messages are kept so the cost stays flat.

## Build

Requirements: macOS with Xcode, CMake (`brew install cmake`) and JUCE 8 cloned next to this repo:

```bash
git clone --depth 1 --branch 8.0.15 https://github.com/juce-framework/JUCE.git ../JUCE
cmake -B build-dev -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build-dev -j8                     # plugin (copied to ~/Library/Audio/Plug-Ins) and tests
./build-dev/Tests_artefacts/Release/Tests       # tests
auval -v aumu Dgdr Dgvr                         # AU validation
```

### Try it without Ableton
`Render` runs the whole plugin: it analyses the take, simulates the transport and writes `bateria.wav` (drums), `mezcla.wav` (mix), `bateria.mid` and `panel.png`.

```bash
cmake -B build-tools -DDG_BUILD_TOOLS=ON && cmake --build build-tools --target Render -j8
build-tools/Render_artefacts/Release/Render.app/Contents/MacOS/Render take.wav 110 out/ [style 0-5] [start bar]
```

### Resources (`Resources/`)
They are generated with the tools in `tools/` and committed to the repo. You only need to rebuild them if the source data changes:

```bash
tools/fetch_kit.sh                                                         # samples into tools/data/brd
build-tools/KitBuilder_artefacts/Release/KitBuilder tools/data/brd Resources/kit
# Groove MIDI Dataset (MIDI only) unzipped into tools/data/gmd:
# https://storage.googleapis.com/magentadata/datasets/groove/groove-v1.0.0-midionly.zip
build-tools/GrooveBuilder_artefacts/Release/GrooveBuilder tools/data/gmd/groove Resources/grooves.bin
```

### Installer
`scripts/package.sh` builds `dist/deGuevara-Drummer-<version>.pkg` (universal, VST3 + AU). For macOS to open it on other machines it has to be signed and notarized with an Apple Developer account (see the variables at the top of the script).

## Roadmap
- [ ] MCP server: control the drummer from Claude, a terminal or any MCP client
- [x] Listen to the song from Ableton through a sidechain, without exporting
- [ ] Drummer personas ("play like…")
- [ ] Windows (VST3)

## How it compares
- **EZdrummer 3, Bandmate** (Toontrack): analyses audio or MIDI, suggests grooves from its library and aligns the kick to transients. It works on fragments: sections are cut by hand.
- **Logic Pro Drummer / Session Players**: "Follow" aligns kick and snare to another track. Logic only, set up region by region.
- **deGuevara Drummer**: understands the whole song (structure and arrangement are automatic), runs natively in Ableton and can be directed in plain language.

## License
[AGPL-3.0](LICENSE). Third-party data and libraries: see [CREDITS.md](CREDITS.md).
