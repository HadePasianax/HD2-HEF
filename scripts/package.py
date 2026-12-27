from pathlib import Path
import json
from zipfile import ZipFile, ZIP_DEFLATED

root = Path(__file__).resolve().parents[1]
version = json.loads((root / 'hellforge-mod.json').read_text())['version']
out = root / 'dist' / f'HD2-HEF-{version}.zip'
out.parent.mkdir(exist_ok=True)
files = ['hellforge-mod.json', 'icon.png', 'hef.ini', 'README.md', 'LICENSE',
         'third-party/LIBRARY-LICENSE-MIT.txt', 'THIRD-PARTY-NOTICES.md', 'docs/DEVELOPERS.md',
         'include/hef_status.h', 'include/hef_content.h', 'include/hef_discovery.h', 'include/hef_attachments.h', 'docs/ATTACHMENTS.md', 'docs/PASSIVES.md', 'docs/API.md', 'docs/LIMITS.md']
with ZipFile(out, 'w', ZIP_DEFLATED) as archive:
    archive.write(root / 'build/hef.dll', 'hef.dll')
    archive.write(root / 'vendor/hellforge-sdk-20/LICENSE-SDK', 'third-party/LICENSE-SDK')
    for name in files:
        archive.write(root / name, name)
print(out)

for lab, label in [('attachment', 'Attachment'), ('content', 'Content-Filtering'), ('status', 'Status')]:
    folder = root / 'examples' / (lab + '-lab')
    manifest = json.loads((folder / 'hellforge-mod.json').read_text())
    build = root / 'build' / manifest['id']
    dest = out.parent / f"HEF-{label}-Lab-{manifest['version']}.zip"
    with ZipFile(dest, 'w', ZIP_DEFLATED) as archive:
        for name in ['hellforge-mod.json', 'icon.png', manifest['code']['dll']]:
            archive.write(build / name, name)
        for name in ['LICENSE', 'third-party/LIBRARY-LICENSE-MIT.txt', 'THIRD-PARTY-NOTICES.md']:
            archive.write(root / name, name)
        archive.write(root / 'vendor/hellforge-sdk-20/LICENSE-SDK', 'third-party/LICENSE-SDK')
        archive.write(folder / 'README.md', 'README.md')
    print(dest)
