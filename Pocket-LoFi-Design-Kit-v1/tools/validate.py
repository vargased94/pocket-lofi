from pathlib import Path
import json,hashlib,wave
import jsonschema
from PIL import Image
R=Path(__file__).resolve().parents[1]
for p in R.rglob('*.json'): json.loads(p.read_text())
for p in (R/'schemas').glob('*.json'): jsonschema.Draft202012Validator.check_schema(json.loads(p.read_text()))
for f in json.loads((R/'tests/fixtures-index.json').read_text()): jsonschema.validate(json.loads((R/f['path']).read_text()),json.loads((R/'schemas'/ (f['schema']+'.schema.json')).read_text()))
for p in (R/'assets/samples/development').glob('*.wav'):
 with wave.open(str(p)) as w: assert (w.getnchannels(),w.getsampwidth(),w.getframerate(),w.getnframes())==(1,3,48000,24000)
for p in (R/'design/screenshots/320x240').rglob('*.png'):
 a=Image.open(p); b=Image.open(R/'design/screenshots/640x480'/p.relative_to(R/'design/screenshots/320x240')); assert a.size==(320,240) and b.size==(640,480); assert a.resize((640,480),Image.Resampling.NEAREST).tobytes()==b.tobytes()
if (R/'MANIFEST.json').exists():
 for f in json.loads((R/'MANIFEST.json').read_text())['files']: assert hashlib.sha256((R/f['path']).read_bytes()).hexdigest()==f['sha256']
print('PASS: JSON, schemas, fixtures, WAV headers, PNG dimensions and nearest scaling, manifest if present')
