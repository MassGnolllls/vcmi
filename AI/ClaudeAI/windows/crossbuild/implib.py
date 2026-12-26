import re, subprocess as sp, sys
from pathlib import Path
dll, name, out = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
t=sp.run(['llvm-readobj-18','--coff-exports',str(dll)],stdout=sp.PIPE,check=True).stdout.decode(errors='replace')
names=re.findall(r'^\s+Name: (\S+)\s*$',t,re.M)
d=out.with_suffix('.def'); d.write_text('LIBRARY '+name+'\nEXPORTS\n'+'\n'.join(names)+'\n')
sp.run(['llvm-lib-18','/nologo','/machine:x64','/def:'+str(d),'/out:'+str(out)],check=True)
print(name,len(names),'exports',out.stat().st_size)
