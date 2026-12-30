"""Build worldwide locality index, overview roads and offline region bounds.
Usage: python worldwide.py PATH_TO_GEOGRAPHY_CHALLENGE PATH_TO_OFFLINE_MAPS
Python 3.12 (standard library). No network or regional installations needed.
"""
import sys,csv,re,struct,unicodedata
from pathlib import Path
from zipfile import ZipFile
game,maps=map(Path,sys.argv[1:3])
out=Path(__file__).resolve().parents[1]/"Assets/StreamingAssets"
core=maps/"crates/offline-maps-core/src"
catalog=(core/"regions_data.rs").read_text(encoding="utf-8")+"\n"+(core/"package.rs").read_text(encoding="utf-8")
fields=[]
for section in catalog.split("Region = Region {")[1:]:
    bounds=section.split('},')[0]
    rid=re.search(r'id: "([^"]+)"',bounds)[1]
    coords=[float(re.search(r'\b'+k+r':\s*([0-9.-]+)',bounds)[1]) for k in ('west','south','east','north')]
    fields.append((rid,*coords))
assert len(set(x[0] for x in fields))==540
with (out/'regions.tsv').open('w',encoding='utf8') as f:
    for row in fields: print(*row,sep='\t',file=f)
def key(name):
    return ''.join(c for c in unicodedata.normalize("NFD",name.lower()) if c.isalnum())
def clean(s):
    return ' '.join(s.split())
def newrank(n,kind):
    if kind=='capital' or n>=500000: return 5
    if n>=100000 or kind=='adm1': return 7
    if n>=30000: return 9
    if n>=5000 or kind=='adm2': return 11
    return 13
towns={}
with (game/'source_data/cities.csv').open(encoding='utf-8-sig',newline='') as f:
    for r in csv.DictReader(f):
        if r['type'] in ('historical','abandoned','county','area','province','region','religious','section','banner','district','oblast','prefecture','adm4'):continue
        try:
            x,y=float(r['longitude']),float(r['latitude'])
            pop=int(r['population'] or 0)
        except ValueError: continue
        name=clean(r['name'])
        if not name or not (-180<=x<=180 and -90<=y<=90) or x==y==0:continue
        code=r["country_code"]
        k=(code,key(name),round(x,3),round(y,3))
        if k in towns and towns[k][1]>=pop:continue
        towns[k]=(newrank(pop,r['type']),pop,name,x,y,code,clean(r['country_name']),clean(r['state_name']),r['state_code'],r['timezone'],r['population_year'])
with (out/'localities.tsv').open('w',encoding='utf8') as f:
    for row in sorted(towns.values(),key=lambda t:(t[0],-t[1],t[2])):
        print(*row,sep='\t',file=f)
print('Localities',len(towns),'country codes',len(set(t[0] for t in towns)),flush=True)
# The overview build's country filter discards roads with empty sov_a3.
# Read its original WGS84 polylines to include them, with no tile seams.
with ZipFile(maps/'data/overview-build/ne/ne_10m_roads.zip') as src:
    attrs=src.read('ne_10m_roads.dbf')
    shapes=src.read('ne_10m_roads.shp')
n,h,length=struct.unpack_from('<IHH',attrs,4)
fields={}
pos=1
for k in range(32,h-1,32):
    name=attrs[k:k+11].strip(b'\0').decode()
    fields[name]=slice(pos,pos+attrs[k+16])
    pos+=attrs[k+16]
offset=100
count=points=0
with (out/'roads.bin').open('wb') as f:
    f.write(b'RDS1')
    for i in range(n):
        row=attrs[h+i*length:h+(i+1)*length]
        size=struct.unpack_from('>I',shapes,offset+4)[0]*2
        s=shapes[offset+8:offset+8+size]
        offset+=size+8
        kind=row[fields['type']].strip()
        level=row[fields['level']].strip()
        if kind.startswith(b'Ferry') or level in (b'Ferry',b'U/C') or kind==b'Track':continue
        rank=0 if row[fields['expressway']].strip()==b'1' or level==b'Interstate' else 1 if kind==b'Major Highway' or level in (b'Federal',b'E') else 2
        if struct.unpack_from('<I',s)[0]!=3:continue
        parts,total=struct.unpack_from('<II',s,36)
        offsets=struct.unpack_from('<'+'I'*parts,s,44)+(total,)
        begin=44+4*parts
        for start,end in zip(offsets,offsets[1:]):
            if end-start<2:continue
            path=list(struct.iter_unpack('<dd',s[begin+start*16:begin+end*16]))
            if any(abs(a[0]-b[0])>180 for a,b in zip(path,path[1:])):continue
            f.write(struct.pack('<BI',rank,len(path)))
            f.write(b''.join(struct.pack('<ff',*pt) for pt in path))
            count+=1
            points+=len(path)
print('Overview road segments',count,'vertices',points)

