# minichord advanced firmware

This is the **advanced firmware** for the [minichord](https://minichord.com), Ben Poilvé's instrument. It's experimental, and Key & Cable makes it, not Ben: please report problems with it as below, not to him. Ben's own firmware, the classic firmware, is in [his repository](https://github.com/BenjaminPoilve/minichord).

What it adds, among other things:

- a setting for each harp plate, and plate detect, which knows the plate fitted: the drum pads, the chord plates, the bent board, the joystick harp and more
- circuit bends on the knobs
- your own drum kit: up to thirteen of your own sounds, sent from minicontrol
- chord progressions sent into chord memory from a computer
- updates from minicontrol, with no Teensy Loader

Each [release](https://github.com/keyandcableco/minichord/releases) says what it changed.

**Install it** in [minicontrol](https://minicontrol.keyandcable.com): open **settings**, then **firmware**, then **update the firmware**. Or download the hex from the [latest release](https://github.com/keyandcableco/minichord/releases/latest).

**Report problems** on the [minicontrol issue tracker](https://github.com/keyandcableco/minicontrol/issues) or on [r/minichord](https://www.reddit.com/r/minichord/).

The minichord, its hardware and the firmware this grows from are Ben's work. His README follows, unchanged.

---

# minichord 

This repository contains the source file both for the minichord itself and its documentation. 

[![Watch the video](https://github.com/BenjaminPoilve/minichord/blob/main/documentation/site/ressources/thumbnail.png)](https://www.youtube.com/watch?v=66Gu4NNnHgA)

To discuss the state of the project, features or share music, please head to the [minichord forum](https://minichord.discourse.group/categories).

## Documentation 

The best way to get to know this project is to visit the [minichord website](https://minichord.com/) which contains the documentation of the project. 

In particular it contains:

- the [user manual of the minichord](https://minichord.com/user_manual/)
- the [assembly guide of the minichord](https://minichord.com/assembly/)

This documentation is build with mkdocs and the relevant source and build script is available in the [documentation folder](https://github.com/BenjaminPoilve/MiniChord/tree/main/documentation).

## Hardware 

The hardware folder contains the necessary ressources to build a minichord. 

All hardware is provided under a Creative Commons Attribution-NonCommercial 4.0 International Public
License (CC BY-NC 4.0). 

In particular it contains: 

- the [files necessary to manufacture the PCB](https://github.com/BenjaminPoilve/MiniChord/tree/main/hardware/PCB)
- the [full BOM of the project](https://github.com/BenjaminPoilve/MiniChord/tree/main/hardware/BOM)
- the [3D enclosure files](https://github.com/BenjaminPoilve/MiniChord/tree/main/hardware/3D/rendering)
- the [keycap routing files](https://github.com/BenjaminPoilve/MiniChord/tree/main/hardware/graphics)

## Firmware 

The firmware folder contains the project firmware and necessary programming ressources.

All software is provided under a 3-clause BSD License.

In particular it contains: 
- the [Hex firmware](https://github.com/BenjaminPoilve/MiniChord/blob/main/firmware/firmware.hex)
- the full [PlatformIO project](https://github.com/BenjaminPoilve/MiniChord/tree/main/firmware)
- the [minicontrol software](https://github.com/BenjaminPoilve/MiniChord/tree/main/firmware/minicontrol)


## Alternative control platforms

Minichord users have developed some very cool alternative platforms that interface with the minichord. 
- the [minichord Sound Lab](https://minichorddrawn.github.io/minichord-soundlab/#play)
- [Keyandcableco's minicontrol](https://keyandcableco.github.io/minicontrol/)

Make sure to test them as they offer many alternative features!

## Media 

Here is a list of available media related to the project (to be completed) :

- a technical video about [the minicontrol system](https://www.youtube.com/watch?v=h-6qkhU_WoA&t=933s)
- a short [audio demo of selected presets](https://minichord.com/ressources/audio_demo.mp3)
- a [review of the project by Hainbach](https://www.youtube.com/watch?v=zQC3umGRGbM)
- an [interview I gave for the launch of the project with SeeedStudio](https://www.youtube.com/watch?v=swZKdO71dLo)
- a [folder of videos from minichord users](https://github.com/BenjaminPoilve/minichord/tree/main/documentation/docs/ressources/video) 

## Contact 

For any information about the project, don't hesitate to write at info@minichord.com
