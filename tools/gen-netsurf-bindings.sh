#!/bin/sh
# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
for tool in cc make flex bison zip; do
    command -v "$tool" >/dev/null || { echo "missing host tool: $tool" >&2; exit 1; }
done
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
# build the generator for the host, not for project9
make -C "$root/usr/netsurf/nsgenbind" -j1 \
    NSSHARED="$root/usr/netsurf/buildsystem" PREFIX="$work/host" \
    CC=cc BUILD_CC=cc VARIANT=release install
mkdir -p "$work/duktape"
cd "$root/usr/netsurf/browser"
"$work/host/bin/nsgenbind" -D -I content/handlers/javascript/WebIDL \
    content/handlers/javascript/duktape/netsurf.bnd "$work/duktape"
test -s "$work/duktape/binding.h"
test -s "$work/duktape/Makefile"
# save generated C and headers rather than the host executable
cd "$work"
zip -r "$root/netsurf-bindings.zip.tmp.zip" duktape
mv "$root/netsurf-bindings.zip.tmp.zip" "$root/netsurf-bindings.zip"
printf 'Generated: %s\n' "$root/netsurf-bindings.zip"
