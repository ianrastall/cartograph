# Cartograph C17 0.2.1 – handoff

30 December 2026. Exploring, practice rounds, the capital and biggest cities of each country, settings and text size, installer. See the [migration](docs/migration.md). 0.2.1 corrects capitals. Installed on the user's account and committed locally on 30 December 2026; nothing is published, and there is no remote.

**This is a geography quiz, not a road map.** 0.1.0 also had streets, roads, exact borders and detailed shores from the user's 250 GB of Offline Maps, and 160,756 towns. The user tried it and wanted none of that: capital, biggest cities, and that's it. It is all in commit `066d2a8` if it is ever needed. Don't bring it back unasked.

## Layout

| Folder | Holds |
| --- | --- |
| `core/` | C17 library: reading the atlas, finding the place at a point, search, and drawing the map into 32-bit pixels. `cartograph.h` is all that others use. Only `file_windows.c` touches the system. |
| `cli/` | `cartograph-cli`: search, place at a point, map as a BMP file |
| `viewmodels/` | Qt Core only. `AtlasModel`: the chosen place, its card, search, and movements of the map. Reads the atlas in the background. `QuizModel`: the rounds; it tells `AtlasModel` what the map may show. |
| `services/` | `Settings`: the file `%LOCALAPPDATA%\Cartograph C17\settings.ini`. Values that make no sense count as missing. |
| `app/` | Qt Widgets: `MapView` shows the picture and the names, `PracticePanel` the question and the result, `MainWindow` the rest. `TextSize` holds rules that are run again when the size changes: put every fixed size through it. `smoke.cpp` is the test that uses the window. |
| `installer/` | `build.ps1` makes the installer, `stage.ps1` collects what is shipped, `test.ps1` tries it, `licences/` goes beside the program. |
| `content/` | The atlas, unchanged but for 15 capitals, and `cities.tsv`. The build puts it beside the programs. |
| `tests/reference/` | What the original C# code answers. `tools/reference/run.ps1` makes it again, and `core/fold_table.inc` with it (needs .NET 10 and the Unity project). |

## Cities

`tools/cities.txt` says which cities each country has, the biggest first: two or three, five for large countries, eight for the largest, and the capital if it is not among them. It is written by hand, because the populations in the original's data are missing or wrong too often to choose by. `tools/cities.py` finds their positions in the original's `localities.tsv` and writes `content/atlas/cities.tsv`; `tools/cities_fixes.py` has other spellings and the few positions that were missing or wrong.

The capitals of the original are partly out of date. `tools/capitals.py` corrects 15 of them and makes `content/atlas/atlas.bin` from the original's; it also says by which rule. All others were compared with the Factbook entries inside the atlas. After a change run `capitals.py`, build (`cities.py` asks `cartograph-cli`), `cities.py`, `tools/reference/run.ps1`, and renew `content/SHA256SUMS`.

`cg_chart_cities` decides which to name: first the chosen country's, then the capitals of countries that are large enough in the picture, then their other cities. With divisions open, only that country's. `MapView::cities` puts each name on a free side of its dot. During a round there are none until the question is answered.

In a search, a city whose name is typed in full comes first ("milan" is Milan, not Lombardy, whose capital it is), unless its country has the same name.

## The window on the screen

Windows may open a window behind a taskbar at the top, where its title bar cannot be reached; the user has theirs there. `MainWindow::keepOnScreen` moves the window into the free part of the screen: at the start, also for a position saved earlier, when the taskbar or the screen changes, and after larger text. The rule itself is `app/placement.hpp`. The offscreen screens of the tests have no taskbar, so check a change with a real one.

## Tests

`build.ps1 cartograph Debug` and `Release`: 8 of 8 each, 3 seconds for Release and 11 for Debug.

- **core.atlas** – all places, borders, rivers and lakes as the original reads them; 3,000 points; the places in 200 searches in the same order; 9 pictures of the map equal in every pixel to the original's without roads; every city in its country and none twice, every capital there, never more than nine in a country; which are named in a view; 48 damaged or shortened files that are refused or read without harm.
- **cli.search** – the command line.
- **viewmodel.atlas** – cards, divisions, cities, dragging, a missing atlas, closing while it still reads.
- **viewmodel.quiz** – whole rounds of every game in every part of the world, Find on Map and Capitals in every country with divisions, and that no question shows its answer on the map.
- **viewmodel.settings** – what is kept, 300 damaged files, no place to write; where a window goes with a taskbar at the top or left.
- **app.screen**, **app.screen-150**, **app.screen-small** – on virtual screens of 2560 × 1440, the same at 150 %, and 1366 × 768: the real window off screen, used with keys, mouse and buttons: among others, a round on the map with the mouse alone and one with the keyboard alone, larger text, and that a second window has everything the first one was left with. `CartographC17 --smoke-test <folder>` also saves pictures; outside the tests it needs `QT_QPA_FONTDIR` (the build makes `fonts`) and a screen file from `tests/`, or it fails.
- `installer/test.ps1` (half a minute, not part of `build.ps1`) – a trial installer with another name and identity, in a scratch folder: refusal while the program is open, complete atlas, licences, shortcut, start without developer tools on the path, update, removal, settings kept.

## Speed

Release, this computer, best of three, against the C# code under .NET 10 (not Unity):

| | C# | C17 |
| --- | ---: | ---: |
| Open the atlas | 898 ms (with all towns) | 42 ms |
| World, 1016 × 712 | 20.5 ms | 8 ms |
| Brazil, 2560 × 1700 | 54.9 ms | 19 ms |
| Italy, 1016 × 712 | 14.2 ms | 4 ms |

Naming the cities takes 4 ms at most (Release, 930 × 740, France at 18 zoom levels).

Drawing fits into a frame at 60 Hz except for very large pictures. No assembly: nothing measured asks for it yet. Try drawing on several cores first.

## Different from the original on purpose

- No streets, no roads, and only the capital and the biggest cities.
- After a wrong click the round says which place was clicked.
- In Find on Map and Flags the answer is marked with its own name, not with its capital.
- The part of the world is chosen from a list. The original steps through them with a button.
- The map can be played with the keyboard, by the cross in the middle.
- Names keep clear of the buttons on the map at any window size.

## Checked by hand on 30 December 2026

- 0.1.0 and 0.2.0 started on an invisible desktop of this computer (3840 × 2160 at 200 %, taskbar at the top): 0.1.0 opens at line 0, behind the taskbar, which ends at 96. 0.2.0 opens below it, also with the position that 0.1.0 had saved.
- City positions against Natural Earth's list of major towns, which has 548 of them: none is off by more than 0.2° now. The others are in their country.

## Known gaps

- The atlas gives Gaza City as the capital of Palestine and Bir Lehlou as that of Western Sahara, both disputed. Neither is asked in a round. The Factbook text for Equatorial Guinea still speaks of Malabo.
- Scores are not kept after a round, as in the original.
- Not yet tried with a screen reader or high contrast. The colours are fixed, so high contrast is not followed.
- The installer is not signed.
- Windows' own text size counts at the start; a change while the program is open shows the next time.
- Opening the divisions of a country fits its main land mass, as in the original; Hokkaido is partly out of view in Japan.
- Pictures are only equal if the compiler does not combine floating-point operations. Keep `/fp:precise`, the default, and no `/arch:AVX2` with contraction.

## When Qt is updated

Run `tools/qt_notices.py` again for the list of others' work in Qt; it says when the text of a licence is missing. `tools/icon.py` draws the icon.
