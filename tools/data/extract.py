"""Extract Natural Earth layers from Offline Maps. Requires mapbox-vector-tile 2.3."""
import sqlite3, sys, gzip, struct, math
from pathlib import Path
from mapbox_vector_tile import decode

z = 6
db = sqlite3.connect(Path(sys.argv[1]).resolve().as_uri()+"?mode=ro", uri=True)
cities, lines, lakes = {}, [], []
def geo(p):
    lon = (x + p[0]/extent) * 360 / (1<<z) - 180
    lat = math.degrees(math.atan(math.sinh(math.pi*((y+p[1]/extent)*2/(1<<z)-1))))
    return lon, lat
for x,y,data in db.execute("select tile_column,tile_row,tile_data from tiles where zoom_level=?", (z,)):
    for key,layer in decode(gzip.decompress(data)).items():
        if key not in ("places","rivers","water"): continue
        extent = layer["extent"]
        for f in layer["features"]:
            prop, g = f["properties"], f["geometry"]
            c=g["coordinates"]
            if key == "places":
                if g["type"]!="Point" or not prop.get("name"): continue
                lon,lat=geo(c)
                if abs(lon)<=180: cities[prop["name"], round(lon,2), round(lat,2)] = (int(prop["rank"]),lon,lat,prop["name"])
            elif key == "rivers":
                for line in (c if g["type"]=="MultiLineString" else [c]):
                    lines.append([geo(p) for p in line])
            elif prop.get("kind")!="ocean":
                for poly in (c if g["type"]=="MultiPolygon" else [c]):
                    lakes.append([geo(p) for p in poly[0]])
with open(sys.argv[2],"wb") as out:
    def write(fmt,*args): out.write(struct.pack("<"+fmt,*args))
    write("i",len(cities))
    for rank,lon,lat,name in sorted(cities.values()):
        name=name.encode()
        write("iffi",rank,lon,lat,len(name))
        out.write(name)
    for group in (lines,lakes):
        write("i",len(group))
        for path in group:
            write("i",len(path))
            for p in path: write("ff",*p)
print(len(cities),len(lines),len(lakes))
