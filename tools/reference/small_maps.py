"""Makes tests/maps: the few tiles that the views in Streets.cs need, from regions installed by Offline Maps.
Usage: python tools/reference/small_maps.py <folder of the regions>. Reads them only."""
import glob, json, math, os, shutil, sqlite3, sys
here = os.path.dirname(os.path.abspath(__file__))
to = os.path.join(here, '..', '..', 'tests', 'maps')
views = {'ad': (1.52, 42.51, (65, 130, 300, 519, 2300, 5200, 12000)), 'mc': (7.42, 43.735, (65, 130, 300, 519, 2300, 5200, 12000)),
         'us-il': (-89.18, 37.005, (2300, 5200, 12000))}
row = lambda lat: (1 - math.log(math.tan(math.pi / 4 + lat * math.pi / 360)) / math.pi) / 2
if os.path.exists(to): shutil.rmtree(to)
for region, (x, y, zooms) in views.items():
    version = json.load(open(os.path.join(sys.argv[1], region, 'active.json')))['version']
    source = sqlite3.connect('file:%s?mode=ro' % os.path.join(sys.argv[1], region, 'versions', version, 'package.mbtiles').replace('\\', '/'), uri=True)
    folder = os.path.join(to, region, 'versions', version)
    os.makedirs(folder)
    open(os.path.join(to, region, 'active.json'), 'w').write(json.dumps({'schema': 1, 'version': version}, separators=(',', ':')))
    out = sqlite3.connect(os.path.join(folder, 'package.mbtiles'))
    out.executescript('CREATE TABLE tiles (zoom_level integer, tile_column integer, tile_row integer, tile_data blob);'
                      'CREATE UNIQUE INDEX tile_index on tiles (zoom_level, tile_column, tile_row);CREATE TABLE metadata(name TEXT,value TEXT);')
    out.executemany('INSERT INTO metadata VALUES (?,?)', [('attribution', '© OpenStreetMap contributors, Geofabrik'), ('license', 'ODbL 1.0')])
    for zoom in zooms:
        scale = min(640 / 366, 480 / 183) * zoom
        across, down = 640 / scale, 480 / scale                      # the vertical scale is at least as large
        z = min(14, max(6, round(math.log2(1080 / max(.001, across)))))
        for level in (z,):
            n = 2 ** level
            for i in range(math.floor((x - across / 2 + 180) / 360 * n), math.floor((x + across / 2 + 180) / 360 * n) + 1):
                for j in range(math.floor(row(y + down / 2) * n), math.floor(row(y - down / 2) * n) + 1):
                    found = source.execute('SELECT tile_data FROM tiles WHERE zoom_level=? AND tile_column=? AND tile_row=?', (level, i, n - 1 - j)).fetchone()
                    if found: out.execute('INSERT OR IGNORE INTO tiles VALUES (?,?,?,?)', (level, i, n - 1 - j, found[0]))
    out.commit()
    print(region, out.execute('SELECT count(*), sum(length(tile_data)) FROM tiles').fetchone())
    out.close()
