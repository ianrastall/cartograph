# What Cartograph is made of

**The program** is in the public domain. See LICENSE.

**Qt 6** (Core, Gui, Widgets and the Windows platform plugin) is used under the GNU Lesser General Public License, version 3: `LGPL-3.0-only.txt` and `GPL-3.0-only.txt`. It is linked dynamically: you may replace the Qt files beside the program with your own build of the same version. Its source is at <https://download.qt.io/archive/qt/>. Work of others inside Qt is listed in `Qt-third-party.txt`.

**The Microsoft Visual C++ runtime** is included under the terms of Visual Studio for redistributable files.

## The atlas

| Part | From | Terms |
| --- | --- | --- |
| Facts on the cards | The World Factbook, CIA, through [factbook.json](https://github.com/factbook/factbook.json) | CC0 1.0 |
| Towns (`localities.tsv`), and names, codes and centres of divisions | [Countries, States and Cities Database](https://github.com/dr5hn/countries-states-cities-database) by dr5hn and contributors | [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/). The adapted database in `atlas` is under the same licence |
| Rivers, lakes, roads and major towns | [Natural Earth](https://www.naturalearthdata.com/) | Public domain |
| Boundaries and centres | geoBoundaries, GeoNames, and © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) | See `data/Boundaries.md`; OpenStreetMap: ODbL 1.0 |
| Streets, exact borders, detailed shores and water, not included: read from regions the user has installed with Offline Maps | © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), prepared by Geofabrik | [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/) |
| Flags | [Flagpedia](https://flagpedia.net/download/images) | |

The folder `data` holds the detailed records of the sources.
