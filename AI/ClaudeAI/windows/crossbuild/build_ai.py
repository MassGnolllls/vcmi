# ClaudeAI.dll for Windows x64, built here with clang-cl against the published VCMI_lib.dll (same headers: lib/ and include/ are unchanged since commit 9e30824)
import os, re, sys
from pathlib import Path
W=Path(os.environ.get('CAI_WIN','/home/claude/win')); SRC=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parents[4]
O=W/'o_ai'; O.mkdir(exist_ok=True)
AI=SRC/'AI/ClaudeAI'
cm=(AI/'CMakeLists.txt').read_text()
srcs=[]
for m in re.findall(r'^\s+(\S+\.cpp)\s*$',cm,re.M):
    srcs.append((AI/m.replace('${battleAIDir}','../BattleAI')).resolve())
srcs.append(AI/'main.cpp')
# the profile compiled in, as cmake's configure_file does it
t=(AI/'ProfileDefault.h.in').read_text().replace('@CAI_PROFILE_CONTENT@',(SRC/'config/ai/claudeai/profile.json').read_text())
p=O/'ProfileDefault.h'
if not p.exists() or p.read_text()!=t: p.write_text(t)
ms=W/'ms'; vc=ms/'VC/Tools/MSVC/14.29.30133'; inc=ms/'sdk/c/Include/10.0.22621.0'
dep=lambda k:[next((W/'deps/b').glob(k+'*/p'))][0]
boost=next(d for d in sorted((W/'deps/b').glob('boost*/p')) if (d/'include/boost').is_dir())
tbb=dep('onetb')
incs=[AI,AI/'Adventure',AI/'Combat',O,SRC,SRC/'lib',SRC/'include',boost/'include',tbb/'include']
sysinc=[vc/'include',inc/'ucrt',inc/'um',inc/'shared',inc/'winrt']
flags=['--target=x86_64-pc-windows-msvc','-fms-compatibility-version=19.29','/nologo','/MD','/std:c++20','/EHsc','/bigobj','/O2','/Ob2','/DNDEBUG','/D_WIN32_WINNT=0x0600','/DBOOST_ALL_NO_LIB','/DBOOST_ALL_DYN_LINK','/D_CRT_SECURE_NO_WARNINGS','/D_SCL_SECURE_NO_WARNINGS','/utf-8','/W0','/GS','/Gy','/Gw',
 '-Xclang','-ivfsoverlay','-Xclang',str(W/'overlay.yaml')]
q=lambda s:str(s).replace(' ','$ ')
L=['ninja_required_version = 1.10','builddir = '+str(O),
 'flags = '+' '.join(flags)+' '+' '.join('/I'+q(i) for i in incs)+' '+' '.join('/imsvc'+q(i) for i in sysinc),
 'rule cc','  command = clang-cl-18 $flags /FI'+q(AI/'StdInc.h')+' /c $in /Fo$out /showIncludes','  deps = msvc','  description = CC $in',
 'rule link','  command = lld-link-18 /nologo /dll /machine:x64 /opt:ref,icf /subsystem:windows,6.00 /out:$out $in /libpath:'+q(W/'lib')+' /libpath:'+q(boost/'lib')+' /libpath:'+q(tbb/'lib')+' vcmi.lib boost_filesystem.lib boost_locale.lib boost_system.lib tbb12.lib ws2_32.lib mswsock.lib advapi32.lib user32.lib msvcrt.lib msvcprt.lib vcruntime.lib ucrt.lib kernel32.lib','  description = LINK $out']
objs=[]
for s in srcs:
    if s.name=='StdInc.cpp': continue
    o=O/(s.stem+'.obj'); objs.append(o); L.append(f'build {q(o)}: cc {q(s)}')
L.append(f'build {q(O/"ClaudeAI.dll")}: link '+' '.join(q(o) for o in objs))
L.append('default '+q(O/'ClaudeAI.dll'))
(O/'build.ninja').write_text('\n'.join(L)+'\n'); print(len(objs),'objects',boost,tbb)
