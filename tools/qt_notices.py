"""Writes installer/licences/Qt-third-party.txt: what others contributed to the parts of Qt that Cartograph ships,
from Qt's own bill of materials, with the texts of their licences.
Usage: python tools/qt_notices.py <folder with qtbase-*.spdx> <folder with Qt's licence texts>"""
import glob, os, re, sys

sbom, texts = sys.argv[1:]
source = open(glob.glob(os.path.join(sbom, 'qtbase-*[0-9].spdx'))[0], encoding='utf-8').read()
own = {k: t.strip() for k, t in re.findall(r'LicenseID: (\S+)\nExtractedText: <text>(.*?)</text>', source, re.S)}
here = os.path.dirname(os.path.abspath(__file__))
own['HPND-sell-variant'] = open(os.path.join(here, 'HPND-sell-variant.txt'), encoding='utf-8').read().strip()   # from Qt's source
parts, used = {}, set()
for block in re.split(r'\n(?=PackageName: )', source)[1:]:
    name = block.split('\n')[0][len('PackageName: '):]
    if not re.match(r'(Bundled|Core_|Gui_|Widgets_|QWindowsIntegrationPlugin_)', name): continue
    licence = re.search(r'PackageLicenseConcluded: (.*)', block).group(1)
    owner = re.search(r'PackageCopyrightText: (?:<text>(.*?)</text>|(.*))', block, re.S)
    owner = (owner.group(1) or owner.group(2) or '').strip() if owner else ''
    short = re.sub(r'^Bundled|^.*_Attribution_', '', name)
    if 'Qt-Commercial' in licence or licence == 'NOASSERTION': continue
    parts.setdefault((short.lower(), licence), (short, licence, owner))
    used.update(w for w in re.split(r'[\s()]+', licence) if w not in ('AND', 'OR', 'WITH', ''))
out = ['Qt 6 contains the work of others, listed here with its owners and licences.',
       'The texts of the licences follow the list.', '']
for short, licence, owner in sorted(parts.values(), key=lambda p: p[0].lower()):
    out += [short, '    ' + licence] + ['    ' + l.strip() for l in owner.splitlines() if l.strip()] + ['']
missing = []
for name in sorted(used):
    file = os.path.join(texts, name + '.txt')
    text = own.get(name) or (open(file, encoding='utf-8').read().strip() if os.path.exists(file) else None)
    if text is None: missing.append(name); continue
    out += ['=' * 78, name, '=' * 78, '', text, '']
with open(os.path.join(here, '..', 'installer', 'licences', 'Qt-third-party.txt'), 'w', encoding='utf-8', newline='\n') as f:
    f.write('\n'.join(out))
print(len(parts), 'parts,', len(used), 'licences, without text:', missing)
