# Cartograph

A geography quiz and atlas for Windows, all offline: every country with its capital and biggest cities, the divisions of 211 countries, and a study card for each place. It has a C17 core and a C++23 window made with Qt. It is an early version, called **Cartograph C17** on the Start menu. It grew out of [Geography Challenge](https://github.com/ianrastall/geography-challenge) and a version made with Unity.

![France, its biggest cities and its study card](docs/preview.png)

## Install

Download `CartographC17Setup.exe` from the [latest release](https://github.com/ianrastall/cartograph/releases/latest) and run it. It is for 64-bit Windows 10 or 11, installs for the current user, needs no administrator rights, and adds **Cartograph C17** to the Start menu. A later installer updates the copy that is there. It is not signed, so Windows may warn about it. Remove it under Installed apps; the settings stay in `%LOCALAPPDATA%\Cartograph C17`.

## What works

- Drag to move, scroll to zoom, click a place for its card. Fit shows everything.
- Search countries, divisions, capitals and the biggest cities, also as "Valencia Spain".
- Open a country's divisions and go back. Go to a random place.
- Cards with essentials, geography or everything known.
- The map names the capital and the biggest cities: two or three in most countries, up to nine in the largest. Click a name for its card.
- Labels and water can be switched off.
- Practice in rounds of ten: **Find on Map**, **Capitals** and **Flags**, for the world, a part of it, or the divisions of a country. Missed places can be practised again.
- **A−** and **A+** change the size of the text and everything around it, up to 200 % as far as the screen has room (Ctrl with +, − or 0).
- The window, the switches, the text size and the practice area are remembered. Each start opens another country. The window always opens clear of the taskbar, on whichever side of the screen it is.

![A round of capitals](docs/practice.png)

![Text at 125 %](docs/larger-text.png)

Rounds can be played with the mouse or with the keys: 1 to 4 answer, Space or Enter goes on, Escape leaves. On the map, the arrow keys move, + and − zoom, and Enter picks the place under the cross in the middle.

Everything it shows comes with it, so it never needs the internet. What is left to do is in the [migration plan](docs/migration.md).

## Build and test

This needs Visual Studio 2026 with C++, CMake 3.28, Ninja, PowerShell 7 and Qt 6 for MSVC (x64). In an x64 developer prompt of Visual Studio, with `Qt6_ROOT` set to the folder of Qt:

    cmake --preset windows-msvc-release
    cmake --build --preset windows-msvc-release
    ctest --preset windows-msvc-release

    pwsh -File tools\preview.ps1
    pwsh -File installer\build.ps1

`preview.ps1` makes `build\preview\CartographC17.exe`, which starts with a double-click. `installer\build.ps1` builds, tests and makes `CartographC17Setup.exe` (needs Inno Setup 6), and `installer\test.ps1` tries a copy of it in a scratch folder. See [HANDOFF.md](HANDOFF.md) for the details.

## Data

The atlas comes unchanged from the earlier Unity version, except for the short list of cities and 15 corrected capitals; `content/SHA256SUMS` lists the files and `content/credits` the sources and their licences. Factbook figures are archival. Some boundaries are historical, and the coordinates of a city may be those of a nearby centre. Flags are from Flagpedia. Rivers and lakes are from Natural Earth. Boundaries and centres include geoBoundaries, GeoNames and © OpenStreetMap contributors. The countries-states-cities database and data derived from OpenStreetMap are used under the ODbL 1.0.

## Licence

The program is in the public domain ([Unlicense](LICENSE)). Qt and the data have their own terms: [NOTICE.md](NOTICE.md).
