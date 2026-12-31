#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# OpenSSL pour Android (arm64), compilé depuis les sources officielles : Qt en a besoin pour
# toute connexion HTTPS. La branche 3.5 est suivie jusqu'en avril 2030 ; pour une nouvelle
# version, changer les deux lignes ci-dessous (somme publiée à côté de l'archive).
# Usage : ANDROID_NDK_HOME=… packaging/android/openssl.sh <dossier de sortie>
set -euo pipefail
version=3.5.10
sum=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03

out=$(mkdir -p "$1" && cd "$1" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
curl --retry 6 --retry-all-errors --retry-delay 10 -sSLfo openssl.tar.gz \
    "https://github.com/openssl/openssl/releases/download/openssl-${version}/openssl-${version}.tar.gz"
echo "${sum}  openssl.tar.gz" | sha256sum -c -
tar xzf openssl.tar.gz --strip-components=1

# Qt cherche libssl_3.so et libcrypto_3.so : Android n'accepte pas de numéro après « .so ».
sed -i 's/^\( *\)shared_extension => "\.so",/&\n\1shlib_variant => "_3",/' Configurations/15-android.conf
export ANDROID_NDK_ROOT="$ANDROID_NDK_HOME"
bin=$(echo "$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/*/bin)
export PATH="$bin:$PATH"
# Des pages de 16 Ko : Android 15 les demande sur les téléphones récents.
./Configure android-arm64 shared no-tests no-docs -U__ANDROID_API__ -D__ANDROID_API__=28 \
    -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384 > configure.log || { cat configure.log; exit 1; }
make -j"$(nproc)" SHLIB_VERSION_NUMBER= build_libs > make.log 2>&1 || { tail -50 make.log; exit 1; }
for lib in libcrypto_3.so libssl_3.so; do
    llvm-strip --strip-all "$lib"
    cp "$lib" "$out/"
done
cp LICENSE.txt "$out/"
