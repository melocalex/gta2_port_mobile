#!/bin/sh
# Case-insensitive file layer test on a CASE-SENSITIVE filesystem (tmpfs in the container; the macOS mount is
# case-insensitive and qemu-user cannot read directories on the container's overlay fs, so tmpfs it is).
# /dev/shm/csroot/data mirrors /w/data with every file a symlink whose NAME is rewritten to lowercase, UPPERCASE
# or Mixed case. Boots Downtown and compares frame 60 with the run on the original tree. Run: ./dk.sh 'sh tests/case_test.sh'
set -e
R=/dev/shm/csroot; rm -rf $R; mkdir -p $R/player
python3 - <<'PY'
import os, random
random.seed(7)
src='/w/data'; dst='/dev/shm/csroot/data'
def recase(n):
    k=random.randrange(3)
    return n.lower() if k==0 else n.upper() if k==1 else n.title()
count=0
def walk(s,d):
    global count
    os.makedirs(d,exist_ok=True)
    for name in sorted(os.listdir(s)):
        p=os.path.join(s,name); new=recase(name)
        if os.path.isdir(p): walk(p,os.path.join(d,new))
        else: os.symlink(p,os.path.join(d,new)); count+=1
walk(src,dst)
print("mirrored",count,"files with random case")
PY
ls $R/data | head -6 | tr '\n' ' '; echo
export SDL_VIDEODRIVER=dummy GTA2PORT_DISTRICT=wil GTA2PORT_FAKECLOCK=30 GTA2PORT_FRAMES=60 GTA2PORT_SHOT=60
GTA2PORT_OUT=/tmp/cs_a qemu-mipsel-static -cpu 74Kf -L /usr/mipsel-linux-gnu out/gta2 $R 2>&1 | grep -E "^\[|crash|Fatal" | cut -c1-160
GTA2PORT_OUT=/tmp/cs_b qemu-mipsel-static -cpu 74Kf -L /usr/mipsel-linux-gnu out/gta2 gameroot 2>&1 | grep -E "^\[|crash|Fatal" | cut -c1-160
md5sum /tmp/cs_a/frame_00060.bmp /tmp/cs_b/frame_00060.bmp
cmp /tmp/cs_a/frame_00060.bmp /tmp/cs_b/frame_00060.bmp && echo "IDENTICAL: random-case tree gives the same picture as the original tree"
