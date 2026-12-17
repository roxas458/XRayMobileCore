#!/usr/bin/env python3
# Usage: python3 ios/tools/rename_mobile.py <repo>  -- applied once per branch before the iOS changes.
# XR_PLATFORM_ANDROID -> XR_PLATFORM_MOBILE (iOS port). Android defines both, so Android builds are unchanged.
import os,sys
root=sys.argv[1]
skip={'src/Common/Platform.hpp'}
exts=('.cpp','.h','.hpp','.inl','.c','.cxx','.mm','.m')
n=0;files=0
for d,_,fs in os.walk(os.path.join(root,'src')):
    for f in fs:
        if not f.endswith(exts): continue
        p=os.path.join(d,f); rel=os.path.relpath(p,root)
        if rel in skip: continue
        b=open(p,'rb').read()
        if b'XR_PLATFORM_ANDROID' not in b: continue
        c=b.count(b'XR_PLATFORM_ANDROID'); n+=c; files+=1
        open(p,'wb').write(b.replace(b'XR_PLATFORM_ANDROID',b'XR_PLATFORM_MOBILE'))
print(files,'files',n,'occurrences')
