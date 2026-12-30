#!/bin/bash
# Builds VISL: ps5/build/visl-small.elf (packed, the one of the releases) and ps5/build/visl.elf
#
# Needs clang, clang++, ld.lld and the llvm tools, nasm, python 3 (pillow, numpy, capstone)
# and the ps5-payload-sdk:  export PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk
set -e
cd "$(dirname "$0")/ps5"
[ -d "$PS5_PAYLOAD_SDK/target" ] || { echo "Set PS5_PAYLOAD_SDK to the folder of the ps5-payload-sdk first."; exit 1; }
for tool in clang clang++ ld.lld llvm-objcopy llvm-readelf llvm-nm llvm-strip nasm python; do
    command -v $tool > /dev/null || { echo "$tool is missing."; exit 1; }
done

echo "1/6 tables and start script"
mkdir -p build/pc build/ps5
cp data/* build/
clang -I. host/off.c -o build/off.exe
build/off.exe | tr -d '\r' > build/imp_off.txt
L=../third/luau
INC="-I$L/Common/include -I$L/Compiler/include -I$L/Compiler/src -I$L/Ast/include -I$L/Bytecode/include"
for f in $L/{Common,Compiler,Ast,Bytecode}/src/*.cpp; do
    o=build/pc/$(basename "$f" .cpp).o
    [ -f "$o" ] || echo "$f $o"
done | xargs -r -P 8 -L 1 sh -c "clang++ -std=c++20 -O2 -DNDEBUG -w $INC -c \$0 -o \$1"
clang++ -std=c++20 -O2 -w $INC host/luauc.cpp build/pc/*.o -o build/luauc.exe
build/luauc.exe src/prelude.luau build/prelude.bc prelude_bc build/prelude_bc.c

echo "2/6 Windows part"
python win/build.py

echo "3/6 phone part"
bash phone/build.sh

echo "4/6 core"
python build.py
python build.py shift # the same code with every place of the game moved: shows where the places are
python ../tools/sites.py

echo "5/6 payload"
python build_payload.py --strip

echo "6/6 packing"
python pack.py build/visl.elf build/visl-small.elf
python -I host/loader.py build/visl.elf build/visl-small.elf
