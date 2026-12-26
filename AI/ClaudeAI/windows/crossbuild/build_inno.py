import os, re
from pathlib import Path
W=Path(os.environ.get('CAI_WIN','/home/claude/win')); I=W/'inno'; O=W/'o_inno'; O.mkdir(exist_ok=True)
on={'INNOEXTRACT_HAVE_ALIGNOF','INNOEXTRACT_HAVE_STD_CODECVT_UTF8_UTF16','INNOEXTRACT_HAVE_STD_UNIQUE_PTR','INNOEXTRACT_HAVE_DECRYPTION','INNOEXTRACT_HAVE_LZMA','INNOEXTRACT_HAVE_BUILTIN_CONV'}
t=(I/'src/configure.hpp.in').read_text()
t=re.sub(r'#cmakedefine01 (\w+)',lambda m:'#define '+m.group(1)+' '+('1' if m.group(1) in on else '0'),t)
(O/'configure.hpp').write_text(t)
r=(I/'src/release.cpp.in').read_text(); print(sorted(set(re.findall(r'\$\{[^}]*\}|@\w+@|\$\{\{.*?\}\}',r)))[:20])
ms=W/'ms'; vc=ms/'VC/Tools/MSVC/14.29.30133'; inc=ms/'sdk/c/Include/10.0.22621.0'; B=W/'deps/b'
boost=next(d for d in sorted(B.glob('boost*/p')) if (d/'include/boost').is_dir()); xz=next(B.glob('xz*/p'))
srcs=[p for d in ('cli','crypto','loader','setup','stream','util') for p in sorted((I/'src'/d).glob('*.cpp')) if p.name not in ('main.cpp','debug.cpp','test.cpp')]
flags=['--target=x86_64-pc-windows-msvc','-fms-compatibility-version=19.29','/nologo','/MD','/std:c++17','/EHsc','/O2','/DNDEBUG','/DNOMINMAX','/DUNICODE','/D_UNICODE','/D_WIN32_WINNT=0x0600','/DBOOST_ALL_NO_LIB','/DBOOST_ALL_DYN_LINK','/D_CRT_SECURE_NO_WARNINGS','/D_SCL_SECURE_NO_WARNINGS','/W0','/Gy','-Xclang','-ivfsoverlay','-Xclang',str(W/'overlay.yaml')]
q=str
L=['flags = '+' '.join(flags)+' '+' '.join('/I'+q(i) for i in [O,I/'src',boost/'include',xz/'include'])+' '+' '.join('/imsvc'+q(i) for i in [vc/'include',inc/'ucrt',inc/'um',inc/'shared',inc/'winrt']),
 'rule cc','  command = clang-cl-18 $flags /c $in /Fo$out','  description = CC $in','rule lib','  command = llvm-lib-18 /nologo /machine:x64 /out:$out $in']
objs=[]
for s in srcs:
    o=O/(s.parent.name+'_'+s.stem+'.obj'); objs.append(o); L.append(f'build {o}: cc {s}')
L.append(f'build {O/"innoextract.lib"}: lib '+' '.join(map(str,objs)))
(O/'build.ninja').write_text('\n'.join(L)+'\n'); print(len(objs))
