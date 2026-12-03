#!/bin/sh
# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
set -eu
LC_ALL=C
export LC_ALL
umask 077
if [ "$#" -ne 3 ]; then
    echo 'usage: mkhello-package.sh private-key generation new-output-directory' >&2
    exit 2
fi
key=$1
generation=$2
out=$3
case $generation in
    ''|0*|*[!0-9]*) exit 2 ;;
esac
if [ "${#generation}" -gt 10 ] || [ "$generation" -gt 2147483647 ]; then
    exit 2
fi
case $key in /*) ;; *) key=$PWD/$key ;; esac
case $out in /*) ;; *) out=$PWD/$out ;; esac
now=$(date +%s)
expires=$((now + 604800))
[ "$now" -ge 1577836800 ] && [ "$expires" -le 2147483647 ] || exit 1
mkdir "$out"
work=$(mktemp -d)
trap 'rm -rf "$work"' 0
trap 'exit 1' 1 2 15
mkdir -p "$work/usr/local/bin" "$out/packages"
chmod 755 "$work/usr/local" "$work/usr/local/bin"
printf '#!/bin/sh\nprintf "hello project9\\n"\n' > "$work/usr/local/bin/hello"
chmod 755 "$work/usr/local/bin/hello"
bytes=$(wc -c < "$work/usr/local/bin/hello" | tr -d ' ')
digest=$(sha256sum "$work/usr/local/bin/hello")
digest=${digest%% *}
{
    printf 'P9META1\npkg\thello\t1.0\ti386\tp9-i386-1\t-\n'
    printf 'd\t0755\tusr/local\nd\t0755\tusr/local/bin\n'
    printf 'f\t0755\t%s\t%s\tusr/local/bin/hello\n' "$bytes" "$digest"
} > "$work/+MANIFEST"
chmod 644 "$work/+MANIFEST"
# use explicit ordered members and normalize metadata before hashing
archive=$out/packages/hello-1.0-i386.tar.gz
tar --format=ustar --owner=0 --group=0 --numeric-owner --mtime=@0 \
    --no-recursion -C "$work" -cf "$work/hello.tar" +MANIFEST usr/local usr/local/bin usr/local/bin/hello
gzip -n -c "$work/hello.tar" > "$archive"
bytes=$(wc -c < "$archive" | tr -d ' ')
digest=$(sha256sum "$archive")
digest=${digest%% *}
{
    printf 'P9PKG1\nrepo\tcurrent\ti386\tp9-i386-1\t%s\t%s\n' "$generation" "$expires"
    printf 'pkg\thello\t1.0\t%s\t%s\t-\n' "$bytes" "$digest"
} > "$out/PACKAGES"
openssl rsa -in "$key" -modulus -noout > "$work/modulus"
awk '
    /^Modulus=[0-9A-F]+$/ && length($0)==776 {
        for(i=9;i<=length($0);i+=2){
            hi=index("0123456789ABCDEF",substr($0,i,1))-1
            lo=index("0123456789ABCDEF",substr($0,i+1,1))-1
            printf "%c",16*hi+lo
        }
    }
' "$work/modulus" > "$out/current.pub"
[ "$(wc -c < "$out/current.pub" | tr -d ' ')" = 384 ] || exit 1
openssl dgst -sha256 -sign "$key" -sigopt rsa_padding_mode:pkcs1 -out "$out/PACKAGES.sig" "$out/PACKAGES"
openssl pkey -in "$key" -pubout -out "$work/public.pem"
openssl dgst -sha256 -verify "$work/public.pem" -signature "$out/PACKAGES.sig" "$out/PACKAGES"
sha256sum "$out/current.pub"
