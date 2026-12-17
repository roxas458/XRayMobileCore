#!/bin/sh
# Сборка перепаковщика текстур .db -> ASTC на ПК (WSL): ./build_astc.sh -> ./xrdb_astc
D=$(cd "$(dirname "$0")" && pwd)
S=$D/../../../src
L=$D/../../../.android-deps/lzo-src
B=/tmp/xrdb_b
G=$D/../../../Externals/gli
INC="-I$L/minilzo -I$L/include -I$L/include/lzo"
mkdir -p $B
cp $S/xrCore/LzHuf.cpp $S/xrCore/Crypto/trivial_encryptor.cpp $S/xrCore/Crypto/trivial_encryptor.h $B/
[ -f $B/minilzo.o ] || gcc -O2 -w -c $INC $L/minilzo/minilzo.c -o $B/minilzo.o || exit 1
g++ -O2 -std=c++17 -w -pthread -I$D/shim -I$B -I$S/xrCore $INC -I$G -I$G/external     $D/xrdb_astc.cpp $B/trivial_encryptor.cpp $B/minilzo.o -o $D/xrdb_astc
