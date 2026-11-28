#!/bin/sh
# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
set -eu
out=${1:-project9-browser-deps}
mkdir "$out"
cd "$out"
: > SOURCES
clone() {
    name=$1
    url=$2
    shift 2
    git clone --depth 1 "$@" "$url" "$name"
    printf '%s %s %s\n' "$name" "$url" "$(git -C "$name" rev-parse HEAD)" >> SOURCES
    rm -rf "$name/.git"
}
clone curl https://github.com/curl/curl.git
clone openssl https://github.com/openssl/openssl.git --branch openssl-3.5
clone zlib https://github.com/madler/zlib.git
clone libpng https://github.com/pnggroup/libpng.git --branch libpng16
clone libjpeg-turbo https://github.com/libjpeg-turbo/libjpeg-turbo.git
clone libwebp https://github.com/webmproject/libwebp.git
clone jitterentropy https://github.com/smuellerDD/jitterentropy-library.git
curl -fL https://ftp.gnu.org/pub/gnu/libiconv/libiconv-1.18.tar.gz -o libiconv-1.18.tar.gz
printf '%s\n' 'libiconv https://ftp.gnu.org/pub/gnu/libiconv/libiconv-1.18.tar.gz' >> SOURCES
sha256sum libiconv-1.18.tar.gz >> SOURCES
cd ..
zip -qr "${out%/}.zip" "$out"
printf '%s\n' "${out%/}.zip"
