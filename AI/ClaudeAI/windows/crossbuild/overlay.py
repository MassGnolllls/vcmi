# case-insensitive view of the Windows headers for clang (VFS overlay): every include root is listed with its files
import json, os, sys
from pathlib import Path
W=Path(os.environ.get('CAI_WIN','/home/claude/win'))
ms=W/'ms'
vc=ms/'VC/Tools/MSVC/14.29.30133'
inc=ms/'sdk/c/Include/10.0.22621.0'
roots=[vc/'include',inc/'ucrt',inc/'um',inc/'shared',inc/'winrt']
def tree(p):
    out=[]
    for c in sorted(p.iterdir()):
        if c.is_dir(): out.append({'type':'directory','name':c.name,'contents':tree(c)})
        else: out.append({'type':'file','name':c.name,'external-contents':str(c)})
    return out
y={'version':0,'case-sensitive':'false','roots':[{'type':'directory','name':str(r),'contents':tree(r)} for r in roots]}
(W/'overlay.yaml').write_text(json.dumps(y))
# import libraries under lower-case names
lib=W/'lib'; lib.mkdir(exist_ok=True)
for d in [vc/'lib/x64',ms/'sdk/c/ucrt/x64',ms/'sdk/c/um/x64']:
    for f in d.rglob('*'):
        if f.is_file() and f.suffix.lower()=='.lib' and f.parent==d:
            t=lib/f.name.lower()
            if not t.exists(): t.symlink_to(f)
print(len(list(lib.iterdir())),'libs')
