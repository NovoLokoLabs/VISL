#!/bin/bash
# build/visl-phone.elf: FruitBasket's phone host (hadobedo, GPL-3.0, changed: see the top of runtime/host.c) + the one screen VISL's apps use
set -e; cd "$(dirname "$0")"; O=../build/phone; mkdir -p $O
export PATH="$PATH" PYTHONIOENCODING=utf-8 PYTHONUTF8=1 PYTHONDONTWRITEBYTECODE=1
SDK=$PS5_PAYLOAD_SDK; W=$(cygpath -m "$SDK" 2>/dev/null || echo "$SDK"); SDK=$(cygpath -u "$SDK" 2>/dev/null || echo "$SDK"); export PATH="$SDK/win:$PATH" SCE_PROSPERO_SDK_DIR="$W"
python visl_app.py $O > $O/screen.txt & S=$!
mkdir -p $O/plain; VISL_PLAIN=1 python visl_app.py $O/plain > $O/plain/screen.txt & S2=$!
python runtime/mkcaves.py $O > /dev/null; python tools/gametable.py header $O/gamesyms.h game/01.002.001.txt > /dev/null
python -c 'import sys; sys.path.insert(0,"layout"); from phonekit import framework; framework.build(sys.argv[1])' $O > $O/files.txt
V=$(sed -n 's/^#define FB_VERSION *"\([^"]*\)".*/\1/p' runtime/proto.h | head -1)
extra=()
for lib in SceLibcInternal SceNet; do
  if [ -f "$W/target/lib/lib$lib.so" ] || [ -f "$W/target/lib/lib$lib.a" ]; then extra+=("-l$lib"); fi
done
clang -target x86_64-sie-ps5 -isysroot "$W" -isystem "$W/target/include" -L "$W/target/lib" -fno-stack-protector -fno-plt -femulated-tls -Wall -Wno-unused-function -Wno-unused-command-line-argument -Os -ffunction-sections -fdata-sections -Wl,--gc-sections -Wl,-s -nostartfiles \
  -o ../build/visl-phone.elf -DPHONED_VERSION="\"$V\"" -DFB_STAMP="\"PHSTAMP:visl:$(date +%s)\"" -Iruntime -I$O runtime/host.c --sysroot "$W" "${VISL_CRT1:-$W/target/lib/crt1.o}" -lc -lkernel_web -lpthread "${extra[@]}"
wait $S; wait $S2; ls -l ../build/visl-phone.elf | awk '{print "phone host", $5}'
python pack.py $O
