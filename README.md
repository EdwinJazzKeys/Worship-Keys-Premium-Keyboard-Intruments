# Worship Keys
## Build (easiest: GitHub)
1. Create a GitHub repository and upload everything in this folder, including `.github`.
2. Actions tab > Build VST3 > Run workflow.
3. Download the WorshipKeys-VST3 artifact.

## Build on your PC
Install Visual Studio 2022 ("Desktop development with C++"), CMake and Git, then:

    cmake -B build -A x64
    cmake --build build --config Release

## Install
Copy `Worship Keys.vst3` to `C:\Program Files\Common Files\VST3`, then rescan in your DAW.

## Samples (none included, so it is silent until you add them)
Open the plugin once. It creates `Documents\Worship Keys\Samples\<sound name>\`.
Add WAV files named by MIDI root note: `36.wav`, `48.wav`, `60.wav` (middle C), `72.wav`.
Reload the plugin, or switch the layer to another sound and back.
Up to 30 seconds of each file plays. There is no looping, so record long pad, string and organ notes.

## Presets
Use "Save preset..." and "Load preset..." at the bottom of the preset menu.
