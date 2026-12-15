"""Publish only the exact binaries pinned by the installed desktop."""
import json, hashlib, shutil, struct
from pathlib import Path
root=Path(__file__).resolve().parents[1]
out=root/'docs/apps'
out.mkdir(parents=True,exist_ok=True)
arm=root/'devices/a5/build/mini/arm'
pinned=json.loads('['+(arm/'hashes.inc').read_text().rstrip().rstrip(',')+']')
catalog=json.loads((root/'apps/catalog.json').read_text())
assert len(pinned)==len(catalog)==6
for row,sha in zip(catalog,pinned):
    name=row['id']+'.pkg'
    payload=(arm/name).read_bytes()
    assert payload[:6]==b'\x7fELF\x01\x01' and struct.unpack_from('<HH',payload,16)==(3,40)
    assert hashlib.sha256(payload).hexdigest()==sha
    assert 64<len(payload)<=262144
    row.update(sha256=sha,bytes=len(payload),file='apps/'+name,abi=1,architecture='armv7-musleabihf',version='1.1.0' if row['id']=='sketch' else '1.0.0')
    (out/name).write_bytes(payload)
(out/'index.json').write_text(json.dumps(catalog,indent=2)+'\n')
print('Verified',len(catalog),'ELF packages,',sum(r['bytes'] for r in catalog),'bytes')
