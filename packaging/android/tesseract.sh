#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Tesseract pour Android (arm64) : le programme qui lit les livres scannés, sans bibliothèque
# d'images (Trait64 lui envoie du BMP), avec l'anglais et le français.
# Usage : ANDROID_NDK_HOME=… packaging/android/tesseract.sh <dossier de sortie>
set -euo pipefail
tesseract=5.5.1
leptonica=1.85.0
data=4.1.0

out=$(mkdir -p "$1" && cd "$1" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
fetch() { curl --retry 6 --retry-all-errors --retry-delay 10 -sSLfo "$1" "$2"; echo "$3  $1" | sha256sum -c -; }
fetch tesseract.tar.gz "https://codeload.github.com/tesseract-ocr/tesseract/tar.gz/refs/tags/$tesseract" \
    a7a3f2a7420cb6a6a94d80c24163e183cf1d2f1bed2df3bbc397c81808a57237
fetch leptonica.tar.gz "https://github.com/DanBloomberg/leptonica/releases/download/$leptonica/leptonica-$leptonica.tar.gz" \
    3745ae3bf271a6801a2292eead83ac926e3a9bc1bf622e9cd4dd0f3786e17205
fetch eng.traineddata "https://raw.githubusercontent.com/tesseract-ocr/tessdata_fast/$data/eng.traineddata" \
    7d4322bd2a7749724879683fc3912cb542f19906c83bcc1a52132556427170b2
fetch fra.traineddata "https://raw.githubusercontent.com/tesseract-ocr/tessdata_fast/$data/fra.traineddata" \
    ced037562e8c80c13122dece28dd477d399af80911a28791a66a63ac1e3445ca
tar xzf tesseract.tar.gz
tar xzf leptonica.tar.gz

build() {
    local name=$1 source=$2
    shift 2
    cmake -S "$source" -B "$name" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF \
        -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a \
        -DANDROID_PLATFORM=android-28 -DANDROID_STL=c++_static -DCMAKE_INSTALL_PREFIX="$work/prefix" \
        -DCMAKE_FIND_ROOT_PATH="$work/prefix" -DCMAKE_PREFIX_PATH="$work/prefix" \
        -DCMAKE_EXE_LINKER_FLAGS="-Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384" "$@" > "$name.log" 2>&1 &&
        cmake --build "$name" --parallel "$(nproc)" >> "$name.log" 2>&1 &&
        cmake --install "$name" >> "$name.log" 2>&1 || { tail -50 "$name.log"; exit 1; }
}
build lept "leptonica-$leptonica" -DENABLE_ZLIB=OFF -DENABLE_PNG=OFF -DENABLE_GIF=OFF -DENABLE_JPEG=OFF \
    -DENABLE_TIFF=OFF -DENABLE_WEBP=OFF -DENABLE_OPENJPEG=OFF
# Tesseract exige la cible CpuFeatures, mais ne s'en sert que sur ARM 32 bits : une cible vide suffit.
mkdir stub
echo 'add_library(CpuFeatures::ndk_compat INTERFACE IMPORTED)' > stub/CpuFeaturesNdkCompatConfig.cmake
build tess "tesseract-$tesseract" -DBUILD_TRAINING_TOOLS=OFF -DGRAPHICS_DISABLED=ON -DDISABLE_CURL=ON \
    -DDISABLE_ARCHIVE=ON -DDISABLE_TIFF=ON -DOPENMP_BUILD=OFF -DENABLE_NATIVE=OFF -DINSTALL_CONFIGS=OFF \
    -DCpuFeaturesNdkCompat_DIR="$work/stub" -DLEPT_TIFF_RESULT=1 # Leptonica sans TIFF
"$(echo "$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/*/bin)/llvm-strip" --strip-all -o "$out/libtesseract.so" "$work/prefix/bin/tesseract"
cp eng.traineddata fra.traineddata "$out/"
cp "tesseract-$tesseract/LICENSE" "$out/LICENSE-tesseract"
cp "leptonica-$leptonica/leptonica-license.txt" "$out/LICENSE-leptonica"
ls -l "$out"
