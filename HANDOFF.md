# Cartograph C17 0.1.0 – handoff

30 December 2026. The first five stages of the [migration](docs/migration.md): exploring, practice rounds and town names, settings and text size, installer, streets; and detailed shores and borders, which the original does not have. Installed on the user's account and committed locally on 30 December 2026; not published, and there is no remote.

## Layout

| Folder | Holds |
| --- | --- |
| `core/` | C17 library: reading the atlas, finding the place at a point, search, and drawing the map into 32-bit pixels. `cartograph.h` is all that others use. Only `file_windows.c` and `package_windows.c` (the SQLite of Windows) touch the system. |
| `cli/` | `cartograph-cli`: search, place at a point, map as a BMP file |
| `viewmodels/` | Qt Core only. `AtlasModel`: the chosen place, its card, search, and movements of the map. Reads the atlas in the background. `QuizModel`: the rounds; it tells `AtlasModel` what the map may show. `StreetLoader`: reads streets on a thread of its own once the map has rested for 150 ms. |
| `services/` | `Settings`: the file `%LOCALAPPDATA%\Cartograph C17\settings.ini`. Values that make no sense count as missing. `offlineMapsFolder()`: where Offline Maps keeps its regions. |
| `app/` | Qt Widgets: `MapView` shows the picture and the names, `PracticePanel` the question and the result, `MainWindow` the rest. `TextSize` holds rules that are run again when the size changes: put every fixed size through it. `smoke.cpp` is the test that uses the window. |
| `installer/` | `build.ps1` makes the installer, `stage.ps1` collects what is shipped, `test.ps1` tries it, `licences/` goes beside the program. |
| `content/` | The atlas, copied unchanged. The build puts it beside the programs. |
| `tests/reference/` | What the original C# code answers. `tools/reference/run.ps1` makes it again, and `core/fold_table.inc` with it (needs .NET 10 and the Unity project). |

## Streets

"Offline Maps" is the user's own program (Jupiter), not the maps of Windows. `%LOCALAPPDATA%\Jupiter\OfflineMaps\settings.json` names the folder; each region has `active.json` with the version in use and `versions/<version>/package.mbtiles`. `core/maps.c` finds the regions of a view through `regions.tsv` and keeps the last 256 tiles, `package_windows.c` opens a package as immutable, so that SQLite neither locks nor repairs it, and only for as long as a view is read, `inflate.c` unpacks and `tile.c` picks the streets.

From zoom 65. Side streets from 520, names from 260. What has been read stays while the map moves, as long as it suits the view; the original clears it at once. A tile that cannot be read is left out, where the original drops the rest of the region.

## Shores and water

Also from zoom 65, with `cg_scene.detailed`; without it `chart.c` draws the pixels of the original. `tile.c` keeps the layers `ocean`, `water_polygons` (without glaciers) and `water_lines`. `ground.c` gives each pixel a label, the place that the outlines of the atlas put there. Sea takes labels away. Land without a label gets that of the nearest outline: exactly where two places compete, by squares of 8 to 16 pixels elsewhere. `cg_chart_pick` answers from the labels, so a click means what the picture shows.

- Some regions leave the sea out of tiles near their edge (gb-cumbria), so the sea of all regions there counts. Where no region has any in a tile, land is only added within 0.1° of an outline.
- The sea comes in pieces with cuts between them, so a shore is only drawn beside land.
- What two regions both contain is drawn once.
- The button Roads hides only the streets, Water hides lakes and rivers; the sea and its shores stay.

## Borders

The tiles have borders as lines only (layer `boundaries`: countries, and states or the like), without the names of what lies on each side. The atlas has the names, but its outlines are up to 6 km off. `borders.c` brings them together:

1. The borders and the sea cut the land of the picture into pieces.
2. A wider picture (0.25° or more to each side, at most 1024 pixels) decides which places a piece may have: those that reach more than 0.08° into it. A smaller part of a place, such as Monaco or Llívia, goes to the piece that it fits best. A piece without any gets the place that has most of it. This picture is kept until the tiles, the layer or the country change.
3. Pixels with a place that their piece may not have get the nearest that it may have.

- Where a piece may have several places, the coarse border between them stays. British counties, for example, have no lines in the tiles.
- Leftovers of up to 64 pixels between two versions of one border belong to the line.
- Up close, land of a country outside all its divisions goes to the nearest division, if one is within 0.1°.
- `cg_maps_borders` reads the tiles around the view as well, which can take a second the first time from the G: drive. `StreetLoader` therefore shows streets and shores first if the borders take more than 100 ms longer.

## Tests

`build.ps1 cartograph Debug` and `Release`: 10 of 10 each, 10 seconds for Release and 28 for Debug.

- **core.atlas** – all places, towns, borders, rivers, lakes and roads as the original reads them; 3,000 points; 200 searches in the same order; 9 pictures of the map equal in every pixel; the towns to be named in 60 views; 48 damaged or shortened files that are refused or read without harm.
- **core.streets** – every street, name and picture of 17 views over the small regions in `tests/maps`, equal to those of the C# code; stopping; the harbour of Monaco and the French town behind it, also with two regions that hold the same tiles, and in a view that shows nothing of Monaco; 4,000 damaged tiles, half of the readable ones also drawn; bad pointers and packages.
- **cli.search** – the command line.
- **viewmodel.atlas** – cards, divisions, towns, dragging, a missing atlas, closing while it still reads.
- **viewmodel.quiz** – whole rounds of every game in every part of the world, Find on Map and Capitals in every country with divisions, and that no question shows its answer on the map.
- **viewmodel.loading** – streets arrive, stay in a drag, go when they do not suit; leaving while they load; no maps, a missing folder.
- **viewmodel.settings** – what is kept, 300 damaged files, no place to write.
- **app.screen**, **app.screen-150**, **app.screen-small** – on virtual screens of 2560 × 1440, the same at 150 %, and 1366 × 768: the real window off screen, used with keys, mouse and buttons: among others, a round on the map with the mouse alone and one with the keyboard alone, larger text, and that a second window has everything the first one was left with. `CartographC17 --smoke-test <folder>` also saves pictures; outside the tests it needs `QT_QPA_FONTDIR` (the build makes `fonts`) and a screen file from `tests/`, or it fails.
- `installer/test.ps1` (half a minute, not part of `build.ps1`) – a trial installer with another name and identity, in a scratch folder: refusal while the program is open, complete atlas, licences, shortcut, start without developer tools on the path, update, removal, settings kept.

## Speed

Release, this computer, best of three, against the C# code under .NET 10 (not Unity):

| | C# | C17 |
| --- | ---: | ---: |
| Open the atlas | 898 ms | 198 ms |
| World, 1016 × 712 | 20.5 ms | 8 ms |
| Brazil, 2560 × 1700 | 54.9 ms | 19 ms |
| Italy, 1016 × 712 | 14.2 ms | 4 ms |

Streets at 2560 × 1440, read once the files are in the cache of Windows, then drawn with the whole map: New York at zoom 3000 (19,772 lines) 21 and 25 ms, Chicago at 130 (64,978) 36 and 23 ms, Delhi at 66 (74,326) 25 and 25 ms. With detailed shores and borders London (300) takes 25 ms to draw, Geneva (200) 51, Shenzhen (700) 59, and the fjords around Bergen (150) 114, the slowest found. The first time a region is opened, 0.6 to 1 second from this computer's G: drive.

Naming the towns takes 5 ms at most (Release, 930 × 740, Belgium at 12 zoom levels).

Drawing fits into a frame at 60 Hz except for very large pictures. No assembly: nothing measured asks for it yet. Try drawing on several cores first.

## Different from the original on purpose

- After a wrong click the round says which place was clicked.
- In Find on Map and Flags the answer is marked with its own name, not with its capital.
- The part of the world is chosen from a list. The original steps through them with a button.
- The map can be played with the keyboard, by the cross in the middle.
- Names keep clear of the buttons on the map at any window size.

## Checked by hand on 30 December 2026

- `streets_test <atlas> G:/Maps <reference>` over the 540 installed regions: 170 random views from the whole world, all equal to the C# code. `Reference.exe <project> <regions> <file> <number of views>` records them.
- 9,857 towns of the atlas in 164 random views of places where countries meet (some seen more than once): exact borders move 173 into the country they are listed under and 20 out of it. Those 20 are eight towns, most with coordinates just across the line (Rafah, Tulkarm, Palzem).
- The damage test with every block of memory ending at a forbidden page, and built with clang's traps for undefined behaviour: clean. The toolchain here has no AddressSanitizer.

## Known gaps

- Divisions without lines in the tiles keep the coarse borders of the atlas, also up close. Exclaves that the atlas does not have get the colour of what is around them, or of the nearest place it may be. The outer breakwater of Gibraltar gets that of Spain.
- The outlines of rivers and lakes on land are not drawn, only their water.
- Street names lie flat, at the middle of a line.
- Scores are not kept after a round, as in the original.
- Not yet tried by hand on a real screen, nor with a screen reader or high contrast. The colours are fixed, so high contrast is not followed.
- The installer is not signed.
- Windows' own text size counts at the start; a change while the program is open shows the next time.
- Opening the divisions of a country fits its main land mass, as in the original; Hokkaido is partly out of view in Japan.
- Pictures are only equal if the compiler does not combine floating-point operations. Keep `/fp:precise`, the default, and no `/arch:AVX2` with contraction.

## When Qt is updated

Run `tools/qt_notices.py` again for the list of others' work in Qt; it says when the text of a licence is missing. `tools/icon.py` draws the icon.
