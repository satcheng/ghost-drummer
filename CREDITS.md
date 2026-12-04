# Credits and third-party licenses

## Groove MIDI Dataset
Jon Gillick, Adam Roberts, Jesse Engel, Douglas Eck and David Bamman. "Learning to Groove with Inverse Sequence Transformations". ICML 2019.
https://magenta.tensorflow.org/datasets/groove

License: [Creative Commons Attribution 4.0](https://creativecommons.org/licenses/by/4.0/). `Resources/grooves.bin` is derived from the dataset: 4/4 bars grouped by style and mapped to the plugin's kit.

## DRSKit
DRSKit v1.0 by the DrumGizmo team (Lars Muldjord, Bent Bisballe Nyeng) and Jes Eiler of [DRSDrums](http://www.drsdrums.dk). https://www.drumgizmo.org

SFZ port with FLAC samples by kinwie: https://github.com/sfzinstruments/DrumGizmo.DRSKit

License: [Creative Commons Attribution 4.0](https://creativecommons.org/licenses/by/4.0/). `Resources/kit/` is derived from it and keeps the same license. Changes: one articulation per kit piece, close mics mixed with overheads and room mics, polarity of the inside kick and bottom snare mics flipped, EQ, compression, soft saturation, shortened kick tail, trimmed and level-matched between velocity layers. Made with `tools/fetch_kit.sh` and `tools/KitBuilder.cpp`.

## JUCE
https://juce.com. Used under the [AGPL-3.0](https://www.gnu.org/licenses/agpl-3.0.html), the same license as this project.
