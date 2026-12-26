# VCMI_launcher.exe for Windows x64 with the entry "Claude AI" (and any further AI library found in the AI folder), built here with clang-cl and the Qt tools of the same Qt line (5.15)
import os, re, subprocess as sp, sys
from pathlib import Path
W=Path(os.environ.get('CAI_WIN','/home/claude/win')); SRC=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parents[4]
LA=SRC/'launcher'; O=W/'o_la'; O.mkdir(exist_ok=True); (O/'translation').mkdir(exist_ok=True)
cm=(LA/'CMakeLists.txt').read_text()
def files(key): return [LA/p for p in cm.split('set(launcher_'+key,1)[1].split(')',1)[0].split()]
ms=W/'ms'; vc=ms/'VC/Tools/MSVC/14.29.30133'; inc=ms/'sdk/c/Include/10.0.22621.0'
B=W/'deps/b'
boost=next(d for d in sorted(B.glob('boost*/p')) if (d/'include/boost').is_dir())
tbb,qt,sdl,mini=[next(B.glob(k+'*/p')) for k in ('onetb','qt','sdl9','miniz')]
zlib=next(d for d in sorted(B.glob('zlib*/p')) if (d/'bin').is_dir())
mods=['QtCore','QtGui','QtWidgets','QtNetwork','QtXml','QtSvg']
inno=W/'inno'
WITH_INNO=(W/'o_inno/innoextract.lib').exists()
defs=['ENABLE_LAUNCHER','ENABLE_EDITOR','ENABLE_FAIR_AI','ENABLE_NULLKILLER_AI','ENABLE_NULLKILLER2_AI','ENABLE_STUPID_AI','ENABLE_BATTLE_AI','ENABLE_MMAI','ENABLE_QT_TRANSLATIONS','VCMI_VERSION_MAJOR=1','VCMI_VERSION_MINOR=7','VCMI_VERSION_PATCH=5',
 'QT_NO_DEBUG','QT_CORE_LIB','QT_WIDGETS_LIB','QT_NETWORK_LIB','QT_GUI_LIB']+(['ENABLE_INNOEXTRACT'] if WITH_INNO else [])
incs=[O,LA,LA/'settingsView',LA/'startGame',LA/'modManager',LA/'aboutProject',LA/'firstLaunch',SRC,SRC/'lib',SRC/'include',SRC/'vcmiqt',boost/'include',tbb/'include',sdl/'include',mini/'include',zlib/'include',qt/'include']+[qt/'include'/m for m in mods]
if WITH_INNO: incs+=[inno/'src',W/'o_inno']
def run(*a): sp.run(list(map(str,a)),check=True)
def newer(o,*i): return not o.exists() or any(p.stat().st_mtime>o.stat().st_mtime for p in i)
srcs=[f for f in files('SRCS') if f.name!='StdInc.cpp']
for ui in files('FORMS'):
    p=O/('ui_'+ui.stem+'.h')
    if newer(p,ui): run('/usr/lib/qt5/bin/uic','-o',p,ui)
for h in files('HEADERS'):
    t=h.read_text(encoding='utf-8')
    if 'Q_OBJECT' in t or 'Q_GADGET' in t:
        p=O/('moc_'+h.stem+'.cpp')
        if newer(p,h): run('/usr/lib/qt5/bin/moc',*['-D'+d for d in defs],'-D_WIN32','-DWIN32',*['-I'+str(i) for i in incs],'-o',p,h)
        srcs.append(p)
names=[]
for f in sorted((LA/'translation').glob('*.ts')):
    q=O/'translation'/(f.stem+'.qm')
    if newer(q,f): run('/usr/lib/qt5/bin/lrelease','-silent',f,'-qm',q)
    names.append('translation/'+f.stem+'.qm')
(O/'translations.qrc').write_text('<RCC><qresource prefix="/">'+''.join(f'<file>{n}</file>' for n in names)+'</qresource></RCC>')
for f in (LA/'resources.qrc',O/'translations.qrc'):
    p=O/('qrc_'+f.stem+'.cpp')
    run('/usr/lib/qt5/bin/rcc','-name',f.stem,'-o',p,f); srcs.append(p)
rc=O/'launcher.rc'
rc.write_text('1 ICON "'+str(LA/'VCMI_launcher.ico')+'"\n1 VERSIONINFO\nFILEVERSION 1,7,5,0\nPRODUCTVERSION 1,7,5,0\nFILEOS 0x40004L\nFILETYPE 0x1L\nBEGIN\nBLOCK "StringFileInfo"\nBEGIN\nBLOCK "040904b0"\nBEGIN\nVALUE "CompanyName", "VCMI Team"\nVALUE "FileDescription", "VCMI Launcher"\nVALUE "FileVersion", "1.7.5"\nVALUE "InternalName", "VCMI_launcher.exe"\nVALUE "OriginalFilename", "VCMI_launcher.exe"\nVALUE "ProductName", "VCMI"\nVALUE "ProductVersion", "1.7.5"\nEND\nEND\nBLOCK "VarFileInfo"\nBEGIN\nVALUE "Translation", 0x0409, 1200\nEND\nEND\n')
run('llvm-rc-18','/no-preprocess','/fo',O/'launcher.res',rc)
flags=['--target=x86_64-pc-windows-msvc','-fms-compatibility-version=19.29','/nologo','/MD','/std:c++20','/EHsc','/bigobj','/O2','/DNDEBUG','/D_WIN32_WINNT=0x0600','/DBOOST_ALL_NO_LIB','/DBOOST_ALL_DYN_LINK','/D_CRT_SECURE_NO_WARNINGS','/D_SCL_SECURE_NO_WARNINGS','/utf-8','/W0','/Gy','/Gw',
 *['/D'+d for d in defs],'\'/DVCMI_VERSION_STRING="1.7.5"\'','-Xclang','-ivfsoverlay','-Xclang',str(W/'overlay.yaml')]
sysinc=[vc/'include',inc/'ucrt',inc/'um',inc/'shared',inc/'winrt']
q=lambda s:str(s).replace(' ','$ ')
libs=['vcmi.lib','vcmiqt.lib']+['Qt5'+m[2:]+'.lib' for m in mods]+['qtmain.lib','SDL2.lib','minizip.lib','zdll.lib','boost_filesystem.lib','boost_locale.lib','boost_system.lib','tbb12.lib']+(['innoextract.lib','boost_iostreams.lib','boost_date_time.lib','lzma.lib'] if WITH_INNO else [])+'ws2_32.lib mswsock.lib advapi32.lib user32.lib shell32.lib gdi32.lib ole32.lib msvcrt.lib msvcprt.lib vcruntime.lib ucrt.lib kernel32.lib'.split()
xz=next(B.glob('xz*/p'))
lp=[W/'lib']+[d/'lib' for d in (qt,boost,tbb,sdl,mini,zlib,xz)]+([W/'o_inno'] if WITH_INNO else [])
L=['ninja_required_version = 1.10','builddir = '+str(O),'flags = '+' '.join(flags)+' '+' '.join('/I'+q(i) for i in incs)+' '+' '.join('/imsvc'+q(i) for i in sysinc),
 'rule cc','  command = clang-cl-18 $flags /FI'+q(LA/'StdInc.h')+' /c $in /Fo$out /showIncludes','  deps = msvc','  description = CC $in',
 'rule link','  command = lld-link-18 /nologo /machine:x64 /opt:ref,icf /subsystem:windows,6.00 /out:$out $in '+q(O/'launcher.res')+' '+' '.join('/libpath:'+q(p) for p in lp)+' '+' '.join(libs),'  description = LINK $out']
objs=[]
for s in srcs:
    o=O/(s.stem+'.obj'); objs.append(o); L.append(f'build {q(o)}: cc {q(s)}')
L.append(f'build {q(O/"VCMI_launcher.exe")}: link '+' '.join(q(o) for o in objs)); L.append('default '+q(O/'VCMI_launcher.exe'))
(O/'build.ninja').write_text('\n'.join(L)+'\n'); print(len(objs),'objects, innoextract',WITH_INNO)
