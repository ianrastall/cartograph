"""Makes content/atlas/atlas.bin from that of the Unity version: capitals.py <original atlas.bin>

The capital is the official one. Where a country divides that among several cities, it is the seat of the executive,
as in Bolivia (La Paz), South Africa (Pretoria) and Sri Lanka (Colombo). Names are the usual English ones.
"""
import pathlib, struct, sys

# country: capital in the original, capital, its longitude and latitude if it is another place
CAPITALS = {
    'Andorra': ('Andorra', 'Andorra la Vella'),
    'Benin': ('Cotonou', 'Porto-Novo', 2.6167, 6.4833),                          # by the constitution; the government sits in Cotonou
    'Burundi': ('Bujumbura', 'Gitega', 29.9246, -3.4264),                        # since 2019
    'Colombia': ('Bogota', 'Bogotá'),
    'Denmark': ('København', 'Copenhagen'),
    'Equatorial Guinea': ('Malabo', 'Ciudad de la Paz', 10.8225, 1.5886),        # by decree of 2 January 2026
    'Faroe Islands': ('Torshavn', 'Tórshavn'),
    'Guam': ('Agana', 'Hagåtña'),                                                # since 1998
    'Ivory Coast': ('Abidjan', 'Yamoussoukro', -5.2767, 6.8161),                 # since 1983
    'Kazakhstan': ('Nur-Sultan', 'Astana'),                                      # again since 2022
    'Palau': ('Melekeok', 'Ngerulmud'),
    'South Africa': ('Cape Town', 'Pretoria', 28.1881, -25.7461),
    'Trinidad and Tobago': ('Port-of-Spain', 'Port of Spain'),
    'Turks and Caicos Islands': ('Grand Turk', 'Cockburn Town'),
    'United Republic of Tanzania': ('Dar es Salaam', 'Dodoma', 35.7395, -6.1722),
}

data = pathlib.Path(sys.argv[1]).read_bytes()
at = 4
def number():
    global at
    at += 4
    return struct.unpack_from('<i', data, at - 4)[0]
def skip(n):
    global at
    at += n
def text():
    n = number()
    skip(n)
    return data[at - n:at].decode('utf-8')

out, done, left = [], 0, dict(CAPITALS)
def replace(start, end, new):
    global done
    out.extend((data[done:start], new))
    done = end

if data[:4] != b'GCA1': sys.exit('Not an atlas.')
number()                                             # layers; only the first, the world, has countries
text()
skip(1)
for _ in range(number()):
    n = number()
    skip(8 * n)
for _ in range(number()):
    name = text()
    text(), text()
    start = at
    capital, end = text(), at
    new = left.pop(name, None)
    if new:
        if new[0] != capital: sys.exit(f'{name}: the capital is {capital}, not {new[0]}.')
        word = new[1].encode('utf-8')
        replace(start, end, struct.pack('<i', len(word)) + word)
    text(), text(), text()
    skip(2)
    if new and len(new) == 4: replace(at, at + 8, struct.pack('<2f', *new[2:]))
    skip(8)
    for _ in range(number()):
        for _ in range(number()):
            n = number()
            skip(4 * n)
if left: sys.exit(f'Not there: {", ".join(left)}')
out.append(data[done:])
(pathlib.Path(__file__).resolve().parent.parent / 'content/atlas/atlas.bin').write_bytes(b''.join(out))
print(len(CAPITALS), 'capitals corrected')
