# Cartograph

An offline atlas for Windows: every country, the divisions of 211 of them, 160,756 towns, and a study card for each place. This is the Oberon version, with a C17 core and a C++23 Qt window. It is an early preview called **Cartograph C17**. The Unity version, Cartograph 0.2.0, stays as it is until this one can replace it.

![Belgium, its towns and its study card](docs/preview.png)

## Install

`CartographC17Setup.exe` installs for the current user, without administrator rights, and adds **Cartograph C17** to the Start menu. A later installer updates the copy that is there. It is not signed, so Windows may warn about it. Remove it under Installed apps; the settings stay in `%LOCALAPPDATA%\Cartograph C17`.

## What works

- Drag to move, scroll to zoom, click a place for its card. Fit shows everything.
- Search countries, regions, cities and capitals, also as "Springfield Illinois".
- Open a country's divisions and go back. Go to a random place.
- Cards with essentials, geography or everything known.
- Towns are named on the map as far as there is room. Click a name for its card.
- Streets with their names, exact borders, detailed shores, lakes and rivers at close zoom, wherever Offline Maps has a region installed.
- Roads, labels and water can be switched off.
- Practice in rounds of ten: **Find on Map**, **Capitals** and **Flags**, for the world, a part of it, or the divisions of a country. Missed places can be practised again.
- **A−** and **A+** change the size of the text and everything around it, up to 200 % as far as the screen has room (Ctrl with +, − or 0).
- The window, the switches, the text size and the practice area are remembered. Each start opens another country.

![A round of capitals](docs/practice.png)

![Text at 125 %](docs/larger-text.png)

Rounds can be played with the mouse or with the keys: 1 to 4 answer, Space or Enter goes on, Escape leaves. On the map, the arrow keys move, + and − zoom, and Enter picks the place under the cross in the middle.

![Streets in Andorra](docs/streets.png)

![Monaco with its harbour and its border](docs/shores.png)

Streets, exact borders and detailed shores need the program Offline Maps for Windows: Cartograph finds its map folder and only ever reads from it. Offline Maps need not be running. Without it, or where no region is installed, the borders, shores, waters and roads of the worldwide overview are shown. Streets, exact borders and detailed shores are © OpenStreetMap contributors.

All that the Unity version does is now here. What is left is in the [migration plan](docs/migration.md).

## Build and test

    pwsh -NoProfile -File D:\oberon\build.ps1 cartograph Release

    pwsh -NoProfile -File D:\oberon\cartograph\tools\preview.ps1

The second line makes `build\preview\CartographC17.exe`, which starts with a double-click.

    pwsh -NoProfile -File D:\oberon\cartograph\installer\build.ps1

This builds, tests and makes `CartographC17Setup.exe` (needs Inno Setup 6). `installer\test.ps1` tries a copy of it in a scratch folder. See [HANDOFF.md](HANDOFF.md) for the details.

## Data

The atlas and its sources come unchanged from the Unity version; `content/SHA256SUMS` lists the files and `content/credits` the sources and their licences. Factbook figures are archival. Some boundaries are historical, and the coordinates of a town may be those of a nearby centre. Flags are from Flagpedia. Rivers, lakes and roads are from Natural Earth. Boundaries and centres include geoBoundaries, GeoNames and © OpenStreetMap contributors. The countries-states-cities database and data derived from OpenStreetMap are used under the ODbL 1.0.

## Licence

The program is in the public domain ([Unlicense](LICENSE)). Qt and the data have their own terms: [NOTICE.md](NOTICE.md).
