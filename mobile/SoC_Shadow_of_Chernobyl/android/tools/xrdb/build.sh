#!/bin/sh
# Сборка распаковщика .db на ПК (WSL): ./build.sh -> ./xrdb_extract
# Исходники LzHuf и шифра берутся из xrCore как есть (копируются во временную папку, чтобы
# "stdafx.h" брался из shim/, а не из xrCore).
D=$(cd "$(dirname "$0")" && pwd)
S=$D/../../../src
L=$D/../../../.android-deps/lzo-src
B=/tmp/xrdb_b
INC="-I$L/minilzo -I$L/include -I$L/include/lzo"
mkdir -p $B
cp $S/xrCore/LzHuf.cpp $S/xrCore/Crypto/trivial_encryptor.cpp $S/xrCore/Crypto/trivial_encryptor.h $B/
gcc -O2 -w -c $INC $L/minilzo/minilzo.c -o $B/minilzo.o || exit 1
g++ -O2 -std=c++17 -w -I$D/shim -I$B -I$S/xrCore $INC \
    $D/xrdb_extract.cpp $B/trivial_encryptor.cpp $B/minilzo.o -o $D/xrdb_extract
