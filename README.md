# Ghost Drummer

A virtual drummer for Ableton Live that listens to your song and plays along to it.

Route your take into its sidechain, play the song once, and the plugin analyses what it heard: where the accents fall, how the energy moves, and how the song is built (intro, verse, chorus, bridge, outro). Then it plays a drum part that follows the take: the kick locks to the low-end accents, repeated sections sound the same, fills and crashes land at the section changes, and the feel comes from real drummers.

VST3 + AU instrument for macOS, built in C++ with JUCE 8.

The interface is in English, or in Spanish when the system language is Spanish.

## Install
Download the installer from the [latest release](https://github.com/satcheng/ghost-drummer/releases/latest) (macOS, Apple Silicon and Intel; signed and notarized by Apple) and open it. It installs the VST3 and AU in `/Library/Audio/Plug-Ins` and the MCP bridge (`ghost-drummer-mcp`, see below) in `/Library/Application Support/Ghost Drummer/bin`. Then rescan plugins in your DAW.

You can also build it from source (see [Build](#build)): the build copies everything to your user folder instead (`~/Library/...`). Use one or the other, or your DAW will list the plugin twice.

Tested in Ableton Live on macOS. It is a standard VST3/AU instrument with a sidechain input, so other DAWs should work, but they haven't been tested yet (see the issues).

## How to use it
1. Put the plugin on a MIDI track in Ableton.
2. In the plugin's **Sidechain** selector, pick the track with your take (or the master). Play the song from bar 1: the plugin listens, and when you stop it analyses what it heard at Ableton's tempo. Playing only part of the song again doesn't throw away your changes; new bars or a new tempo trigger a new analysis.
3. Press play: the drums play in sync. To edit them, drag **Drag MIDI to Ableton** onto a track with a Drum Rack.

The panel only shows information: what the drummer is doing, the song it heard and the agent connection. Everything you change (style, intensity, feel, fills, crashes...) is asked for in a conversation with an AI agent through MCP (see below). The settings are also plugin parameters, so Ableton can automate them.

## Talk to it from an agent (MCP)
The panel only shows information; you change the drums in a conversation. **`ghost-drummer-mcp`** is a small MCP server (stdio, no arguments) that comes with the installer, so it works with any agent or client that supports MCP:

```
/Library/Application Support/Ghost Drummer/bin/ghost-drummer-mcp
```

If you built the project yourself, it is in your user folder instead: `~/Library/Application Support/Ghost Drummer/bin/ghost-drummer-mcp`.

The easiest way, without a terminal: press the icon in the plugin's **Agent** panel. It lists the agents installed on your Mac (Claude Desktop, Codex, Cursor, Windsurf, Gemini CLI, Antigravity) and adds Ghost Drummer to the one you pick; restart that agent so it loads it. The plugin only adds its own entry and keeps a copy of the previous file next to it (`*.ghost-drummer-backup`); if it can't read the file (for example, JSON with comments), it changes nothing.

For any other agent, pick **Copy the request for another agent** and paste the text into its chat: it asks the agent to register the server with the right path, or to give you the exact command if it can't change its own settings. Assistants that only run in the browser or in the cloud can't start a program on your Mac, so they can't use it.

To do it by hand:

| Agent | How |
|---|---|
| Claude Code | `claude mcp add --scope user ghost-drummer -- "<path>"` |
| Codex | `codex mcp add ghost-drummer -- "<path>"` |
| Gemini CLI | `gemini mcp add --scope user ghost-drummer "<path>"` |
| Cursor, Claude Desktop and other clients with a JSON config | add `"ghost-drummer": { "command": "<path>" }` under `mcpServers` |

Then ask things like *"calmer in the bridge"*, *"no fill before the last chorus"* or *"try it funkier"*.

The song structure is detected automatically as a first guess, but that kind of detection always fails on some songs. Telling it is optional: correct just one part (*"the chorus starts at 0:45"*, `set_part`) and the rest stays as detected, or describe the whole song (*"4-bar intro, verse until 20, chorus from 21..."*, `set_structure`). Either way the drummer plays to it: the verse is held back (side stick when it's quiet), the chorus opens up with a crash and a fill into it, the pre-chorus builds.

Tools: `get_song`, `set_style`, `set_setting` (intensity, complexity, feel, humanize, follow, room, volume, and the mix: kick, snare, hi-hat, toms and cymbals levels, compression and brightness), `set_section` (fill, crash and intensity per section), `new_variation`, `set_part` / `set_structure` / `use_detected_structure`, `set_pattern` / `remove_pattern` for a beat of your own (*"give me a drum and bass"*), and `edit_range` / `remove_edit` for a specific moment: *"stop dead at 1:32 until 1:35"*, *"only kick in bar 12"*, *"a fill into 44"*, *"softer from 2:10 to 2:30"*. Positions can be bars as Ableton shows them (`44`, `44.3`, `44.3.2`) or time (`1:32`, `92s`).

The plugin's **Agent** panel shows when an agent is connected and what it changed last, and the song view highlights it and marks every edit.

How it connects: each plugin instance listens on a Unix socket in `~/Library/Application Support/Ghost Drummer/mcp/` (folder `0700`, socket `0600`, and only processes of the same user are served). `ghost-drummer-mcp` connects as soon as the agent starts it and talks to the most recently opened instance. Several agents can be connected at the same time. If none is open, its tools say so, and it keeps looking every second, so the panel shows the agent as soon as you open Ableton. Everything coming from the agent is validated before it touches the plugin, and lines over 1 MB close the connection.

## How it works
- **Analysis** (`Source/analysis/`): onsets per sixteenth note (spectral flux, full band and low end), plus energy and chroma per bar. Structure comes from a self-similarity matrix: Foote novelty, boundaries every 4 or 8 bars, A/B/C labels and a role for each part (intro, verse, chorus, bridge, outro).
- **Generator** (`Source/generator/`, `Source/groove/`): real bars from the Groove MIDI Dataset, chosen by style, energy and complexity. Repeated sections play the same groove, the kick follows the take's low-end accents, and each section gets a crash on entry and a fill at the end. Like any musician, the drummer works from a small repertoire per song: a couple of fill figures that come back with small changes, a tom figure saved for a few phrase endings of the loudest part, and a hi-hat that opens and closes a little. Humanize reuses the original drummer's microtiming.
- **Sampler** (`Source/sampler/`): a 12-piece studio kit (DRSKit, CC-BY 4.0) with up to 8 velocity layers, up to 8 round robins per layer, two alternating crashes, hi-hat choke and hi-hat openness (CC4, also in the exported MIDI), embedded in the plugin. It runs on the audio thread, so it never allocates or blocks.
- **Mix** (`Source/mix/`): a level for each group of pieces, a convolution room, parallel and bus compression, a gentle high shelf for brightness and soft saturation.
- **Listening** (`Source/listen/`): what comes in through the sidechain is written at its place in the song, in mono at 22–24 kHz, without allocating on the audio thread. When the transport stops, new bars are analysed.
- **Control API** (`Source/control/`): what an agent can read and change: the song, the style, global settings, each section and a new variation. A bridge runs each call on the message thread and disconnects when the plugin closes.
- **MCP** (`Source/mcp/`): the MCP protocol on top of the control API, the plugin's local socket server and `ghost-drummer-mcp`.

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
tools/fetch_kit.sh                                                         # DRSKit samples into tools/data/drs
build-tools/KitBuilder_artefacts/Release/KitBuilder tools/data/drs Resources/kit
# Groove MIDI Dataset (MIDI only) unzipped into tools/data/gmd:
# https://storage.googleapis.com/magentadata/datasets/groove/groove-v1.0.0-midionly.zip
build-tools/GrooveBuilder_artefacts/Release/GrooveBuilder tools/data/gmd/groove Resources/grooves.bin
```

### Installer
`scripts/package.sh` builds `dist/Ghost-Drummer-<version>.pkg` (universal: VST3, AU and `ghost-drummer-mcp`). For macOS to open it on other machines it has to be signed and notarized with an Apple Developer account (see the variables at the top of the script).

## Roadmap
- [x] MCP server: control the drummer from any AI agent or MCP client
- [x] Listen to the song from Ableton through a sidechain, without exporting
- [ ] Drummer personas ("play like…")
- [ ] Windows (VST3)

## How it compares
- **EZdrummer 3, Bandmate** (Toontrack): analyses audio or MIDI, suggests grooves from its library and aligns the kick to transients. It works on fragments: sections are cut by hand.
- **Logic Pro Drummer / Session Players**: "Follow" aligns kick and snare to another track. Logic only, set up region by region.
- **Ghost Drummer**: understands the whole song (structure and arrangement are automatic), runs natively in Ableton and can be directed in plain language.

## License
[AGPL-3.0](LICENSE). Third-party data and libraries: see [CREDITS.md](CREDITS.md).
