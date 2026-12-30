# Cartograph on Oberon

**From** `D:\unity\cartograph\Cartograph` (0.2.0, Unity 6000.7.0f1, C#). It is not in version control and stays untouched.
**To** `D:\oberon\cartograph` (C17 core, C++23, Qt 6 Widgets, MSVC).

The core knows nothing of Qt. It takes a scene and returns pixels, so another shell could use it.

| Unity | Oberon | State |
| --- | --- | --- |
| `Atlas.cs` | `core/atlas.c`, `fold.c`, `search.c` | Done, same answers for places; only the biggest cities |
| `Chart.cs` | `core/chart.c` | Done, same pixels as without roads |
| `LivingAtlas.cs`, card in `Study.cs` | `viewmodels/atlas_model.*`, `app/main_window.*` | Done |
| `Explore.cs` | `app/map_view.*`, `app/main_window.*`, cities in view in `core/chart.c` | Done |
| Practice in `Study.cs` | `viewmodels/quiz_model.*`, `app/practice_panel.*` | Done |
| `DisplayScale.cs` | `app/text_size.*` | Done. By steps, and only as far as the screen has room |
| `RegionalRoads.cs`, `VectorTile.cs` | – | Left out on purpose |
| `Verification.cs` | `tests/` | Its checks for what exists are covered |

## Steps

1. **Explore.** Atlas, map, search, cards, divisions, random place. *Done 30 December 2026.*
2. **Practice and town names.** Find on Map, Capitals and Flags with scope by continent, keys 1–4, score and review of the misses, in a view model of its own. Names of cities on the map, that open their cards. A whole round can be played with the mouse alone and with the keyboard alone. *Done 30 December 2026.*
3. **Remembering and size.** Window position, switches, practice area and last opening country, in `%LOCALAPPDATA%\Cartograph C17`. Text size from 80 to 200 %, on top of Windows' own setting. *Done 30 December 2026.*
4. **Installable.** Licence, notices for Qt and the data, icon, per-user Inno Setup installer with its own Start entry **Cartograph C17**. *Done 30 December 2026, tried in a scratch folder.*
5. **Streets, tried and dropped.** 0.1.0 drew streets, exact borders and shores from the packages of another program, Offline Maps. In use it was far too much for a geography quiz. 0.2.0 has the capital and the biggest cities of each country, and needs no other maps. *Decided and done 30 December 2026.*
6. **Replacing the original.** Only once steps 2 to 5 are done: the name Cartograph, version 1.0.
