import sys, zipfile
from pathlib import Path
from urllib.parse import unquote
src=Path(sys.argv[1]); out=Path(sys.argv[2]).resolve()
n=0
for a in sorted(src.glob('*.vsix'))+sorted(src.glob('microsoft.windows.sdk.cpp*.zip')):
    with zipfile.ZipFile(a) as z:
        for i in z.namelist():
            name=unquote(i).replace('\\','/')
            if name.endswith('/'): continue
            low=name.lower()
            if name.startswith('Contents/VC/'): t=Path(name[9:])
            elif '/include/' in low or ('/lib/' in low and '/x64/' in low) or low.startswith(('c/ucrt/x64','c/um/x64')): t=Path('sdk')/name
            else: continue
            t=(out/t).resolve()
            assert out in t.parents, name
            t.parent.mkdir(parents=True,exist_ok=True)
            t.write_bytes(z.read(i)); n+=1
print(n,'files')
