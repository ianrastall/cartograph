"""Makes content/atlas/cities.tsv from tools/cities.txt: country, city, longitude, latitude, 1 for the capital, region, time zone.

cities.py <localities.tsv of the Unity version>
The major towns at the start of physical.bin are the second source. Run capitals.py first if the capitals have changed.
What neither has is in cities_fixes.py. The names and capitals of the countries come from cartograph-cli <atlas> countries.
"""
import collections, pathlib, struct, subprocess, sys, unicodedata
here = pathlib.Path(__file__).resolve().parent
sys.stdout.reconfigure(encoding='utf-8')

def fold(s):
    s = s.translate(str.maketrans('łŁıøØđĐ', 'lLioOdD'))
    return ''.join(c for c in unicodedata.normalize('NFD', s).lower() if c.isalnum())

from cities_fixes import ALIASES, PLACES

towns = collections.defaultdict(list)
for line in open(sys.argv[1], encoding='utf-8'):
    f = line.rstrip('\r\n').split('\t')
    towns[f[5].lower(), fold(f[2])].append((int(f[1] or 0), float(f[3]), float(f[4]), f[7], f[9]))
major = collections.defaultdict(list)
data = (here.parent / 'content/atlas/physical.bin').read_bytes()
at_ = 4
for _ in range(struct.unpack_from('<i', data)[0]):
    rank, x, y, n = struct.unpack_from('<iffi', data, at_)
    major[fold(data[at_ + 16:at_ + 16 + n].decode('utf-8'))].append((-rank, x, y))
    at_ += 16 + n

cli = here.parent / 'build/windows-msvc-release/bin/cartograph-cli.exe'
def ask(*words):
    return subprocess.run([cli, here.parent / 'content/atlas', *words], capture_output=True, encoding='utf-8').stdout

wanted = {}
for line in open(here / 'cities.txt', encoding='utf-8'):
    if line.strip() and line[0] != '#':
        country, names = line.strip().split(': ')
        wanted[country] = names.split(', ')

bad, out, count = [], [], 0
countries = [l.split('\t') for l in ask('countries').splitlines()]
for name in wanted.keys() - {c[0] for c in countries}: bad.append(f'no country {name}')

def find(country, code, city):
    if (country, city) in PLACES: return PLACES[country, city]
    keys = [fold(n) for n in [city] + ALIASES.get((country, city), [])]
    for k in keys:
        if towns[code, k]: return max(towns[code, k])[1:]
    for k in keys:
        here_ = [m for m in major[k] if ask('at', str(m[1]), str(m[2])).strip() == country]
        if here_: return max(here_)[1:] + ('', '')
    return None

for name, code, capital, pinned, x, y in countries:
    capital = capital if len(capital) < 40 else ''
    names = list(wanted.get(name, []))
    same = {fold(capital)} | {fold(a) for a in ALIASES.get((name, capital), [])}
    if capital and not any(fold(n) in same for n in names): names.append(capital)
    for city in names:
        is_capital = fold(city) in same
        at = find(name, code, city)
        if is_capital and pinned == '1': at = (float(x), float(y)) + (at[2:] if at else ('', ''))
        if not at:
            if name in wanted: bad.append(f'{name}: {city} not found')
            continue
        out.append('\t'.join([name, capital if is_capital else city, f'{at[0]:.4f}', f'{at[1]:.4f}', str(int(is_capital)), at[2], at[3]]))
        count += 1
(here.parent / 'content/atlas/cities.tsv').write_text('\n'.join(out) + '\n', encoding='utf-8', newline='\n')
print(count, 'cities in', len({l.split("\t")[0] for l in out}), 'countries')
print('\n'.join(bad))
