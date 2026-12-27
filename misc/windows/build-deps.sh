#!/bin/bash
# build-deps.sh
# Builds SDL2 and OpenAL Soft (DLLs) into deps/windows. The SDL2 of MSYS2 needs SDL3
# Needs MinGW, CMake and Ninja. JOBS = number of parallel jobs
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=$ROOT/deps/windows
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
SDL=2.32.8
AL=1.24.3
JOBS=${JOBS:-$(nproc)}
cd "$WORK"
curl -fsSL -o sdl.tar.gz https://github.com/libsdl-org/SDL/releases/download/release-$SDL/SDL2-$SDL.tar.gz
curl -fsSL -o al.tar.gz https://github.com/kcat/openal-soft/archive/refs/tags/$AL.tar.gz
tar xzf sdl.tar.gz; tar xzf al.tar.gz
# packaged by cmake/package.cmake
licence() {	# <library> <its source folder> [<more files>]
	mkdir -p "$OUT/share/licenses/$1"
	find "$2" -maxdepth 1 -type f \( -iname "COPYING*" -o -iname "LICENSE*" -o -iname "BSD-*" \) -exec cp {} "$OUT/share/licenses/$1/" \;
	[ $# -lt 3 ] || cp "${@:3}" "$OUT/share/licenses/$1/"
}
licence SDL2 SDL2-$SDL
licence openal-soft openal-soft-$AL

cmake -G Ninja -S SDL2-$SDL -B sdl-build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$OUT" -DCMAKE_INSTALL_LIBDIR=lib \
	-DCMAKE_SHARED_LINKER_FLAGS="-static-libgcc" -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST=OFF > sdl.log 2>&1 || { tail -30 sdl.log; exit 1; }
cmake --build sdl-build -j"$JOBS" >> sdl.log 2>&1 || { tail -30 sdl.log; exit 1; }
cmake --install sdl-build >> sdl.log 2>&1

# HRTF data and compiler runtime are built in
cmake -G Ninja -S openal-soft-$AL -B al-build -DCMAKE_BUILD_TYPE=Release -DLIBTYPE=SHARED \
	-DCMAKE_SHARED_LINKER_FLAGS="-static -static-libgcc -static-libstdc++" \
	-DALSOFT_UTILS=OFF -DALSOFT_EXAMPLES=OFF -DALSOFT_TESTS=OFF -DALSOFT_EMBED_HRTF_DATA=ON > al.log 2>&1 || { tail -30 al.log; exit 1; }
cmake --build al-build -j"$JOBS" >> al.log 2>&1 || { tail -30 al.log; exit 1; }
mkdir -p "$OUT"
cp al-build/OpenAL32.dll "$OUT/OpenAL64.dll"
for LIB in bin/SDL2.dll OpenAL64.dll; do
	echo "$LIB:"; objdump -p "$OUT/$LIB" | grep "DLL Name"
done
