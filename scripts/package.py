from pathlib import Path
import json
from zipfile import ZipFile, ZIP_DEFLATED

root = Path(__file__).resolve().parents[1]
version = json.loads((root / 'hellforge-mod.json').read_text())['version']
out = root / 'dist' / f'HD2-HEF-{version}.zip'
out.parent.mkdir(exist_ok=True)
files = ['hellforge-mod.json', 'icon.png', 'hef.ini', 'README.md', 'LICENSE',
         'third-party/LIBRARY-LICENSE-MIT.txt', 'THIRD-PARTY-NOTICES.md', 'docs/DEVELOPERS.md',
         'include/hef_status.h', 'include/hef_content.h', 'include/hef_discovery.h']
with ZipFile(out, 'w', ZIP_DEFLATED) as archive:
    archive.write(root / 'build/hef.dll', 'hef.dll')
    archive.write(root / 'vendor/hellforge-sdk-20/LICENSE-SDK', 'third-party/LICENSE-SDK')
    for name in files:
        archive.write(root / name, name)
print(out)
