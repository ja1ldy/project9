<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->
# Native package infrastructure (format version 1)

Project9's third-party packages are separate from the installer sets described
in [release.md](release.md). This increment supplies two native commands,
`pkgfetch` and `pkgverify`, and specifies a binary repository and archive format.
Update 23b adds `pkg_add -n` for verification without installation, backed by
the native `pkgplan` index and archive validator. The package manager uses
POSIX sh for orchestration and native tools for security-sensitive parsing.
Installation, removal, upgrades, persistent rollback state and the installed
package database are not implemented.

## Repository layout

A static HTTPS origin is sufficient, including a GitHub Pages site. The
proposed repository is `project9-packages`, with separate channel directories:

```
.nojekyll
index.html
current/i386/PACKAGES
current/i386/PACKAGES.sig
current/i386/packages/hello-1.0-i386.tar.gz
stable/i386/PACKAGES
stable/i386/PACKAGES.sig
stable/i386/packages/hello-1.0-i386.tar.gz
```

The current repository is hosted at
`https://ja1ldy.github.io/project9-packages/`. Serve archives as binary files
without HTTP content encoding. Serve direct HTTPS paths with exact lengths or plain HTTP/1.1 chunked
framing; redirects are not supported. A gzip
archive is the body of the response, not an HTTP gzip content encoding.
Publish immutable, versioned archives before publishing their signed index.
The index and signature may briefly disagree during deployment; clients must
reject mismatches, not skip verification. Never publish the signing private key.

## Downloading

```
pkgfetch -o PACKAGES https://example.org/current/i386/PACKAGES
pkgfetch -o PACKAGES.sig https://example.org/current/i386/PACKAGES.sig
```

Replace the example origin with an actual repository. Use a new private
working directory owned by the invoking user (mode 0700). `pkgfetch` accepts
only `https://` with a DNS name or IPv4 literal, an optional numeric port,
and an ASCII path. It uses the existing BearSSL TLS 1.2 client with SNI,
certificate-chain, hostname and certificate-date verification. The default
trust bundle is `/etc/ssl/cert.pem`; `-C` selects an explicitly trusted
alternative for local testing. There is no insecure option. Set the correct
clock and initialize trusted entropy and networking first; see
[networking](networking.md) and [entropy and TLS](entropy-tls.md).

The command requests HTTP/1.1 and identity content encoding. It requires HTTP
200 and either one decimal Content-Length or one chunked transfer encoding,
never both. The decoded body is limited to 64 MiB and headers to 8 KiB.
Chunk sizes are bounded to eight hex digits and at most 65,536 chunk headers
(including the terminating zero chunk). Extensions and nonempty trailers are
not supported. It rejects other transfer encodings, non-identity content
encodings, ambiguous lengths, redirects, close-delimited and incomplete
bodies. It writes only the framed body, not HTTP headers or chunk metadata.
Once the complete framing has been received in authenticated TLS records,
it does not require
TLS close-notify or read beyond that response. The raw `httpsget` command
retains its original close-notify requirement. A 15-second per-I/O poll timeout
is inherited from the TLS client; there is not yet a total transfer deadline.

`pkgfetch` exclusively creates `file.part` with mode 0600. It publishes the
completed body using a hard link to the new output name, never overwriting
an existing output. The temporary file is removed on normal failure; an
interrupted process or power loss can leave a `.part` file. Inspect and
remove stale partial files before retrying. Do not run in a shared or
attacker-writable directory. This is not a crash-durable transaction or an
archive authenticator. The Project9 guest hard-link behavior requires native
qualification. The downloader is part of the optional network installation set.

For troubleshooting, check `date`, `randomseed`, and `ping -c 3 example.org`
(the ping argument is a hostname, not a URL). Run `httpsget example.org /`
to inspect the raw HTTPS response; `pkgfetch` reports the rejected download
stage and the BearSSL error number. TLS error zero does not indicate a valid
HTTP response; it only means no TLS engine error was recorded. Do not bypass
certificate verification to diagnose connectivity.

## Trust and index signatures

The trust anchor is a repository-specific **RSA-3072** public modulus, exactly
384 bytes, unsigned big-endian, with the top bit set and an odd low bit. The
public exponent is fixed at 65537. The binary detached signature is exactly
384 bytes, using RSASSA-PKCS1-v1_5 with SHA-256 (not RSA-PSS, not base64).
`pkgverify` uses the vendored BearSSL i31 RSA verification and SHA-256 code.
No new cryptographic primitives or library dependencies are introduced.

Trust must be established independently of the downloaded repository: obtain
and verify the public key fingerprint through a trusted maintainer channel,
then place the key in a root-controlled location such as
`/etc/pkg/keys/current.pub` (a proposed location, not created by this patch).
Do not accept a key just because it is offered by the repository. Do not keep
the signing key on a Project9 guest or publish it. There is no built-in
production repository key in this increment.

Run in the same private working directory:

```
pkgverify /etc/pkg/keys/current.pub PACKAGES.sig PACKAGES
```

Exit status 0 means the signature matches the exact bytes of a file beginning
with `P9PKG1` followed by LF, no larger than 1 MiB. It does not mean the index
has been parsed or is current, the key is trusted, or any archive is safe.
`pkgverify` rejects non-regular input files and final-component symlinks.
Callers must ensure the key, index and signature cannot be replaced during
verification or subsequent use. A future package manager must use a private,
locked cache, bind the index to the configured repository/channel/architecture/
ABI, enforce expiry and persist the highest accepted generation before use.
Valid signatures on old indexes can otherwise be replayed. Do not implement
automatic key downloads or signature bypasses.

### Host signing (OpenSSL command-line tools)

Generate the key offline on a trusted development host, outside any repository
checkout. This is a one-time operation, not a per-release operation:

```sh
umask 077
openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 \
    -pkeyopt rsa_keygen_pubexp:65537 -aes-256-cbc -out repo-private.pem
openssl rsa -in repo-private.pem -modulus -noout > modulus.txt
sed 's/^Modulus=//' modulus.txt | xxd -r -p > current.pub
wc -c current.pub
sha256sum current.pub
```

Verify that the public key is 384 bytes and retain its fingerprint via a
separate trusted channel. Keep the encrypted private key offline and backed up
securely; publish only the public key and signed files. For each finalized index:

```sh
openssl dgst -sha256 -sign repo-private.pem \
    -sigopt rsa_padding_mode:pkcs1 -out PACKAGES.sig PACKAGES
```

Do not modify or normalize the index after signing. On the host,
`openssl pkey -in repo-private.pem -pubout -out public.pem` and
`openssl dgst -sha256 -verify public.pem -signature PACKAGES.sig PACKAGES`
provide an independent signature check. Key rotation and recovery policy are
not yet implemented in Project9; provisioning a new key requires a trusted
out-of-band update.

## Canonical index grammar

`PACKAGES` is ASCII, LF-terminated, with literal TAB-separated fields. There
are no comments, quoting, escaping, blank lines, control characters other
than TAB/LF, or shell expressions. Maximum index length is 1 MiB, maximum
line length 4095 bytes excluding LF, and maximum 4096 package records.
The first line is `P9PKG1`. The next is exactly one repository header:

```
repo<TAB>channel<TAB>arch<TAB>abi<TAB>generation<TAB>expires
```

The `repo` token is literal. `channel` is `current` or `stable`, `arch` is
`i386`, and `abi` is the provisional identifier `p9-i386-1`. This identifier
must be formally tied to a compatible SDK baseline before publishing real
packages. `generation` is a strictly increasing positive decimal integer;
`expires` is a positive UTC Unix timestamp. Both are bounded by 2147483647
for the current 32-bit implementation. The future client must reject an
expired index, an untrusted clock, or a generation older than the last
accepted one; reuse of a generation must have the same index digest.

The remaining lines have exactly these fields:

```
pkg<TAB>name<TAB>version<TAB>bytes<TAB>sha256<TAB>dependencies
```

* `name`: lowercase ASCII letter or digit followed by at most 63 lowercase
  letters, digits or hyphens. No leading hyphen or empty name.
* `version`: decimal digit followed by at most 63 letters, digits, dots,
  underscores, plus signs or hyphens; exact string equality in version 1.
* `bytes`: positive compressed archive length at most 67108864.
* `sha256`: exactly 64 lowercase hexadecimal digits of the compressed bytes.
* `dependencies`: `-` for none, otherwise a comma-separated list of exact
  `name=version` pairs, at most 32, sorted by name, with no repeated names or
  self-dependency.

Numeric fields use decimal digits with no leading zero. Sort package records
by name in byte order; only one version of each name appears per index.
The archive path is derived as `packages/name-version-i386.tar.gz`; there are
no externally supplied URLs or arbitrary filenames in the index. The
repository identity is the configured HTTPS base, channel and pinned key.
Each repository/channel should have a separate signing key.

The `pkgplan` client validates the complete schema, dependency graph,
archive length and SHA-256 after verifying the index signature. It rejects
requests for packages with dependencies until dependency installation is
implemented. Use these primitives only for testing, not automated installs.
The existing `sha256` command prints archive digests and `sha256 -C checklist
file` verifies a digest from a local checklist. Generate the checklist from
validated signed metadata, not from an unsigned file offered by the server.
For example, after checking the signed index's length and digest manually,
write one `SHA256 (hello-1.0-i386.tar.gz) = ...` line (with the exact signed
hex digest, not the ellipsis) to `CHECKSUM`, then run:

```
sha256 -C CHECKSUM hello-1.0-i386.tar.gz
```

## Package archive format (.tar.gz)

A package is one gzip member wrapping a POSIX USTAR archive. The first member
is a regular file `+MANIFEST`, maximum 1 MiB. The remaining members contain
only `usr/local` and its descendants, with directories preceding children
and sorted bytewise by their canonical paths. No leading slash, leading `./`,
empty path component, `.` or `..` component, trailing slash in the canonical
manifest path, backslash or control character is permitted. Directory tar
names may have one trailing slash, removed for manifest comparison. Use ASCII
letters, digits, dots, underscores, plus signs and hyphens in components,
starting with a letter or digit; limit canonical paths to 100 bytes. No
duplicate members, symlinks, hard links, devices, FIFOs, sockets, sparse files,
PAX/GNU extensions, concatenated gzip members or trailing nonzero tar data.
Only regular files and directories are accepted. The uncompressed stream
must be at most 128 MiB (including tar padding), with at most 4096 payload
entries. The installer must also enforce available disk space and inode
limits. Owners and groups are normalized to uid/gid 0 on the host; an
installer must not honor owner names, special permission bits or arbitrary
extended attributes. Directories are 0755, regular files 0644 or 0755.
No package hooks or maintainer scripts are executed. Package binaries must
match the Project9 i386 ABI; host binaries are not compatible merely because
they are ELF32. An archive must not replace a base system file.

`+MANIFEST` is ASCII with the same TAB/LF restrictions as the index. Its first
line is `P9META1`, followed by one header:

```
pkg<TAB>name<TAB>version<TAB>arch<TAB>abi<TAB>dependencies
```

All values must match the signed repository record and header. Each remaining
line describes exactly one payload path, sorted bytewise, with parent
directories before children:

```
d<TAB>0755<TAB>usr/local/bin
f<TAB>0755<TAB>bytes<TAB>sha256<TAB>usr/local/bin/hello
```

Here `bytes` and `sha256` stand for the exact file size (zero allowed) and
lowercase SHA-256 digest of the uncompressed file. The manifest is itself
covered by the archive digest in the signed index; it is not installed as a
payload file. The archive must contain `usr/local` and all parents under it.
A directory may be shared between packages; a regular file may have only one
owner in the installed database. Streaming decompression and exact archive/manifest matching are implemented
in `pkgplan`. Conflict handling, transactional installation, rollback,
upgrades and removal remain future work. Never pass a downloaded archive directly to root `pax` or
`tar` as a substitute for the forthcoming validator.

## Planned guest layout

* `/bin/pkg_add`: POSIX sh verification frontend.
* `/etc/pkg/keys/`: independently provisioned repository keys.
* `/var/db/pkg/`: root-only installed database and rollback state.
* `/var/cache/pkg/`: root-only downloads and temporary transactions.
* `/usr/local/`: third-party payload only; no changes to the kernel or libc.

The key directory and persistent database are not created automatically by
this increment. The
shell search path is unchanged. The eventual installer must use the native
archive verifier before staging, must not follow symlinks in target parents,
and must prevent collisions with base files or other packages. RAM rescue
changes remain volatile; a future package manager must report that explicitly.

## Testing

Run `make -j4 check-pkg check-netclient check-installer-sets` on the host.
The package tests use Python's existing TLS harness and OpenSSL for test-only
certificates and signatures; no Python or OpenSSL CLI is needed in the guest.
Then build and release as in [release.md](release.md). Boot a disposable guest,
verify entropy, clock and network setup, and fetch a known small static HTTPS
file with an exact Content-Length. Compare its digest with an independently
known value; test a wrong hostname, existing output and HTTP URL. Provision a
test public key and a signed index independently and check both the original
and a tampered copy. Verify the `.part` file is removed on normal failures.
Repeat on the SL510 in Disk and RAM rescue modes. No public repository or
live GitHub Pages compatibility has yet been qualified.

### Update 23a implementation record

AI-assisted changes were checked on the host with GCC 14.2.0. The
`check-pkg` fixtures passed for certificate and hostname rejection, malformed
and oversized responses, truncation, output collision and cleanup, RSA
signatures from OpenSSL, wrong keys, changed bytes, wrong padding/hash,
invalid input sizes and symlinks. The fixture also downloads a signed index,
its signature and a gzip USTAR archive, then compares the compressed digest
with the signed record using independent host hashing. This is not a native
archive parser test. `check-netclient`, `check-random` and
`check-installer-sets` passed. The new binaries and the shared raw HTTPS
client compiled and linked for i386 in both filesystem profiles. Full
installation images, release archives, guest execution, live repository
hosting and physical hardware were not tested for this increment.


## update 23b: repository verification

The public frontend is `pkg_add`, not a monolithic `pkg` command. The first
increment deliberately accepts only `pkg_add -n name`. It fetches the signed
current/i386 index, authenticates it with `/etc/pkg/keys/current.pub`, checks
all records and dependency edges, checks expiry against the system clock,
and derives a package filename. It downloads the archive and authenticates
its length and digest before bounded gzip and USTAR parsing. The parser checks
all payload names, parent directories, modes, sizes and file digests against
the embedded manifest. It does not extract files or execute package contents.
The complete gzip stream must be consumed, including its CRC and length.

The frontend requires root and creates `/root/.pkg-check` exclusively, with
mode 0700. An existing work directory is a failure, not an invitation to
reuse untrusted files. The legacy shell has no trap builtin; interrupted
runs may leave the directory behind. Inspect and remove its files only after
confirming that no package operation is running. Do not use an untrusted key,
index or archive in a directory writable by other users. The verifier trusts
the clock provided by the kernel; its lower-bound check is not a trusted time
source. Expiry alone does not prevent replay of a still-valid older signed
index. Persistent generation tracking and installation are intentionally
blocked until the transaction and rollback design is implemented.

### publish a test package

On the development host, create an encrypted RSA-3072 key with exponent 65537
using the offline procedure above. The host-only `tools/mkhello-package.sh`
creates a new output directory containing a signed current/i386 index, a raw
384-byte public modulus and a small `hello` package containing a POSIX sh
script (not a host ELF binary). It requires the host GNU tar, gzip, sha256sum,
OpenSSL and standard shell utilities. It takes a private key path, a positive
repository generation and a previously nonexistent output directory:

```sh
sh tools/mkhello-package.sh /path/to/repo-private.pem 1 /path/to/new-output
```

The index expires seven days after generation. Use a strictly increasing
generation for each publication. Publish `PACKAGES`, `PACKAGES.sig`,
`current.pub` and `packages/hello-1.0-i386.tar.gz` together under `current/i386/`.
Keep the private key out of all source trees and hosting services. Do not
publish a test key as a production trust anchor. Provision the public modulus
independently or compare its full SHA-256 fingerprint on the guest with the
fingerprint recorded on the trusted host before installing it at
`/etc/pkg/keys/current.pub`. The public key from the repository must not be
trusted merely because the download succeeded. No key is embedded in this
patch.

On Project9 with a correct clock, trusted entropy, networking and a provisioned
key, run `pkg_add -n hello`. Expect the verified archive name followed by
`pkg_add: package verified only; no files installed`. Wrong keys, changed
metadata, expired indexes and malformed archives must fail. A plain
`pkg_add hello` must fail because installation is not yet implemented.

Run `make check-pkg-plan check-pksh-interpreter check-pkg` on the host. The
new validator tests use independently signed positive and negative fixtures;
the shell test exercises the real frontend with isolated mock commands. They
are not a substitute for native guest qualification.
