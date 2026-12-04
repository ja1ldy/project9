<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->
# Native package infrastructure (format version 1)

Project9's third-party packages are separate from the installer sets described
in [release.md](release.md). This increment supplies two native commands,
`pkgfetch` and `pkgverify`, and specifies a binary repository and archive format.
Update 23b adds `pkg_add -n` for verification without installation, backed by
the native `pkgplan` index and archive validator. The package manager uses
POSIX sh for orchestration and native tools for security-sensitive parsing.
Update 23c adds persistent repository rollback state, dependency-free
package installation and an installed manifest database. Update 23d adds
download progress, integrity checking, guarded removal and host publication
tools. Upgrades, dependency installation and automatic crash recovery are
not implemented.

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
verification or subsequent use. The package frontend uses a private, locked
work directory, checks the configured repository channel, architecture and
ABI, and persists the highest accepted generation before use. Stateless
diagnostic tools do not enforce rollback protection. Do not implement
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
for the current 32-bit implementation. The frontend rejects expired indexes
and generations older than the last accepted one; reuse of a generation must
have the same index digest. The client still depends on a correct clock.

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
entries. The installer must also handle disk space and inode exhaustion.
Space preflight and native storage-failure qualification remain pending. Owners and groups are normalized to uid/gid 0 on the host; an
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
in `pkgplan`. Installation stages verified payload files, checks existing
paths and registered ownership, and publishes without overwriting files.
Never pass a downloaded archive directly to root `pax` or `tar`.

## Guest layout

* `/bin/pkg_add`: native launcher for the POSIX sh installation and verification frontend.
* `/bin/pkg_info`: installed database query frontend.
* `/bin/pkg_check`, `/bin/pkg_delete`: integrity check and guarded removal.
* `/usr/libexec/pkg/`: root-owned internal POSIX sh frontends, mode 0644.
* `/etc/pkg/keys/`: independently provisioned repository keys.
* `/var/db/pkg/`: root-only installed database and rollback state.
* `/root/.pkg-check/`: private temporary downloads.
* `/var/db/pkg/install.lock/`: private installation staging directory.
* `/usr/local/`: third-party payload only; no changes to the kernel or libc.

The current public key is bundled in the official root filesystem after
independent provisioning on the development host. The rollback state is
created on first stateful verification; the installed database is created
on first installation. `/usr/local/bin` is appended to the default search
path, after base directories. RAM rescue changes remain volatile.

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

The public frontend is `pkg_add`, not a monolithic `pkg` command. Update
23b initially accepted only `pkg_add -n name`. It fetches the signed
current/i386 index, authenticates it with `/etc/pkg/keys/current.pub`, checks
all records and dependency edges, checks expiry against the system clock,
and derives a package filename. It downloads the archive and authenticates
its length and digest before bounded gzip and USTAR parsing. The parser checks
all payload names, parent directories, modes, sizes and file digests against
the embedded manifest. It does not extract files or execute package contents.
The complete gzip stream must be consumed, including its CRC and length.

The frontend requires root and creates `/root/.pkg-check` exclusively, with
mode 0700. An existing work directory is a failure, not an invitation to
reuse untrusted files. The native frontend preserves the script on SIGINT;
the downloader is interruptible and the planner handles cancellation at
safe boundaries. The script then removes its private temporary downloads.
The native frontend must be used rather than executing the internal script
by hand. Forced termination or power loss may still leave the work directory
behind. Inspect it only after confirming no package operation is running.
Do not use an untrusted key,
index or archive in a directory writable by other users. The verifier trusts
the clock provided by the kernel; its lower-bound check is not a trusted time
source. Expiry alone does not prevent replay of a still-valid older signed
index. Update 23c adds the generation checks described below. Installation
remains blocked until the transaction design is implemented.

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
In the original verification-only increment, `pkg_add hello` was rejected.
The installation increment below enables it.

Run `make check-pkg-plan check-pksh-interpreter check-pkg` on the host. The
new validator tests use independently signed positive and negative fixtures;
the shell test exercises the real frontend with isolated mock commands. They
are not a substitute for native guest qualification.


## update 23c: persistent repository rollback state

The verification frontend now invokes `pkgplan -s` before downloading an
archive and again when verifying it. The stateless `pkgplan` interface is
retained for independent diagnostics, not package installation. Only a
successfully authenticated, unexpired, fully parsed index with a selected
supported package can advance the stored generation. The state is recorded
before accepting an archive; even a later archive or download failure does
not permit rolling back the index. Retrying the identical index is allowed.
An older generation, a different index with the same generation, or a changed
public modulus is rejected. The current and stable channels have independent
records; the frontend still uses only the fixed current repository URL.

The on-disk record is a single ASCII line with literal TAB separators and a
final LF:

```
P9STATE1<TAB>generation<TAB>index-sha256<TAB>key-sha256
```

Generation follows the signed index grammar. Both digests are exactly 64
lowercase hex digits; the key digest covers the raw 384-byte modulus and the
index digest covers the exact signed bytes. The record is
`/var/db/pkg/current` (or `/var/db/pkg/stable` for a stateful diagnostic of
that channel), mode 0600, root owned, regular, with one link. The package
state directory is root owned, mode 0700. Existing parent directories must
be root owned, non-symlink directories with no group or other write access.
The implementation assumes trusted root, local filesystem and exclusive
administration of these paths and the trust anchor.

Stateful calls acquire `/var/db/pkg/lock` using exclusive directory creation.
They never reuse a pre-existing lock or `<channel>.new` file. A filesystem
sync checks for latched storage errors before the record is read. New records
are exclusively created in the state directory, written and closed, synced
with Project9's existing filesystem sync syscall, renamed over the previous
record, and synced again. Failed syncs fail verification. The lock is removed
and its removal synced before returning success. This is not a guarantee
against hardware that lies about flushes or against restoring an older disk
image. Native crash and power-loss behavior still requires qualification.

If interrupted, check that no package process is running. Inspect the state,
lock and any `.new` file as root. Preserve the highest authenticated record;
never delete the current record to fix a rollback error. An interrupted
publication or corrupt state requires maintainer review and authenticated
recovery, not an automatic reset. Key rotation needs a separately designed
trusted migration; changing the pinned key without migration fails closed.
First use, deleted state, a restored disk snapshot, or RAM rescue cannot
provide rollback protection against earlier sessions. The system clock must
still be correct. The installation increment below adds staging and installed ownership
records on top of this state format.

### qualification

Run `make check-pkg-plan check-pksh-interpreter`. The host fixtures test
independently signed increasing generations, exact index reuse, older and
changed generations, expired and tampered indexes, key changes, state file
permissions, corrupt records, links and interrupted-publication artifacts.
The host state directory is an isolated fixture and uses host fsync; guest
code uses the Project9 filesystem sync syscall. On a disposable persistent
Project9 installation, verify generation 1, publish generation 2 with the
same key, verify it, then reboot and retry a valid older generation in an
isolated test repository or with local signed test inputs to `pkgplan -s`.
It must fail without changing the generation 2 record. Do not roll back the
public repository to conduct this test. Restore neither older state nor an
older signing key. Repeat the valid current index after the failure.


## update 23c: staged installation and installed manifests

### bundled trust anchor

The official current repository uses the raw 384-byte RSA-3072 public
modulus with SHA-256 fingerprint
`c894111d34016f08a9a6225f9c7c9e4540828deac3d69e7f5743daad160e526c`.
The maintainer must provide the independently authenticated bytes at
`rootfs/etc/pkg/keys/current.pub` before building a root filesystem. The
root filesystem recipe checks the exact fingerprint and fails if the file
is absent or different. The base set includes the public key at
`/etc/pkg/keys/current.pub`, mode 0644, including in RAM rescue. The key
is not fetched automatically during a build or package operation. Commit
only the public modulus, not the private signing key or passphrase. Key
rotation requires a deliberate source and local state migration.

### installation and database

`pkg_add name` requires root and downloads from the fixed current channel.
`pkg_add -n name` verifies without installing; both authenticate the index,
check expiration and rollback state, and validate the archive. The installer
holds the repository state lock until publication finishes so that a later
index cannot supersede it concurrently. Only dependency-free packages are
supported. Installation never executes package payloads or maintainer scripts.

After acquiring an exclusive staging directory at
`/var/db/pkg/install.lock` (0700), the native validator authenticates the
compressed bytes, validates the manifest, and streams each regular file into
an exclusively created private staging file named `file-N`, where N is the
zero-based manifest entry number. The exact `+MANIFEST` bytes are stored as
`manifest` (0600). No payload path is created until the entire archive,
including the second compressed digest and gzip trailer, has validated.
Existing installed manifests are checked for conflicts, even if an owned
file has been manually removed. Shared directories are allowed. The scan
is bounded to 4096 records and 32 MiB of manifest data, reserving room for
one additional manifest during installation. A corrupt record blocks
installation. All target parents must be root-owned directories without
non-root write access; symlinks and existing regular files are rejected.

The installer syncs staging, creates missing directories in manifest order,
and publishes each regular file using a hard link from its staged inode.
This requires a single filesystem for the database and `/usr/local` and
avoids replacing existing files. Publication is synced before the manifest
is linked to `/var/db/pkg/installed/name` (0600). The installed directory
is root owned and mode 0700. Its records contain the exact `P9META1` manifest
and identify the package version, architecture, ABI, dependencies, file
paths, modes, sizes and hashes. After syncing the record, the installer
removes staging links and the staging directory and syncs again. A duplicate
package name is rejected; upgrades are not implemented.
`pkg_info` lists installed names and versions; `pkg_info name` prints a
summary of the validated installed record. Use `pkg_info -m name` for the
exact manifest. These commands require root and do not check the live
file contents. An authorized administrator can use `doas pkg_add hello`,
`doas pkg_info hello`, `doas pkg_check hello` and `doas pkg_delete hello`.
The static launchers invoke only their fixed system script with a fixed
shell and environment after checking root ownership, filesystem identity,
file types and writable permission bits along both paths. The kernel's
existing ELF-only doas authorization is unchanged. There is no database or installed payload in factory images.

### failure and recovery limits

Validation and preflight failures discard staged files and do not publish
payloads. Once publication begins, a failure can leave directories or files
visible. The staging directory and manifest are retained on publication
failure; interruption during cleanup can leave only part of staging. Further
stateful package commands and whole database queries reject a surviving lock.
Named metadata queries warn and validate the selected record independently.
There is no automatic rollback or recovery. Do not remove either lock to
resume without inspecting the installed record, staged files, inode links
and filesystem state. Use a disposable test disk and restore a trusted image
if recovery is uncertain. Native power-loss and storage-failure behavior
has not been qualified. The design assumes trusted root, a local filesystem,
and no concurrent out-of-band administration of package paths. RAM rescue
can test installation and the bundled key but loses payloads, records and
rollback state on reboot.

### qualification

Run `make check-pkg-plan check-pksh-interpreter check-installer-sets check-pkg`.
The host package fixtures cover successful publication and installed record
queries, duplicate and missing-owned-path conflicts, symlink and writable
parent rejection, invalid signatures and archives, rollback and stale locks.
The release fixture exercises the native launchers, internal scripts and
base-set key path. Host launcher tests cover argument forwarding and rejection
of untrusted paths. Guest tests must cover authorization and execution on disk.
On a disposable guest, verify the bundled key fingerprint, run
`pkg_add -n hello`, `pkg_add hello`, `hello`, `pkg_info` and `pkg_info hello`.
Check that the installed file and record match their authenticated manifest.
A repeated install and nonexistent package must fail without altering the
installed file or record. Reboot a persistent disk and verify the record and
payload remain; repeat the RAM rescue test and confirm they do not persist.
Do not consider host fixtures a substitute for guest crash qualification.

## integrity checking and removal

`pkg_add` reports index retrieval, authentication, the selected version and
compressed size, archive validation, file and directory counts, payload bytes,
and publication. Authenticated staging reports payload bytes at one MiB
intervals, separately from compressed download progress. Stage messages use
standard error so the native helper's archive-name output remains usable by
the shell. A SIGINT before publication cancels the stage, removes its owned
staged files and releases the state lock, while preserving the highest signed
generation. Once publication begins, cancellation is deferred until it
finishes; an I/O failure still retains the transaction. The host fault
injection test interrupts a staged file write and checks cleanup, generation
preservation and successful retry. Native foreground signal delivery still
requires guest testing. The archive download reports received bytes at approximately one MiB intervals
and on completion, with a total when Content-Length is present. No speed or
time estimate is fabricated.

`pkg_check [name]` validates registered files, including mode, size, SHA-256,
owner and link count. It stops on the first error. `pkg_delete name` requires
root, checks the complete package before unlinking any payload, and refuses
modified, missing or unsafe files. It retains directories, including shared
directories. Both commands serialize against the repository state lock.
Removal preserves the manifest in `install.lock/remove` before deleting files
and removes the installed record only after payload removal. A failed or
interrupted removal can leave a partial payload and a retained lock; inspect
on disposable storage before recovery. Named `pkg_info` queries may read an
individually valid installed record while a transaction exists, with an
explicit warning that this is metadata, not proof of payload integrity.
Whole database queries, checks, and mutations still fail closed while a
transaction is retained. Old locks are never removed automatically. Automatic recovery, upgrades and
dependency installation are not implemented. Do not delete state or locks to
bypass these protections.

## host publication tools

`python3 tools/mkpkg.py stage name version new-archive` creates deterministic
USTAR/gzip packages from a private staging tree containing only `usr/local`.
It normalizes permissions, records SHA-256 per file and rejects symlinks,
hard links, special files and paths outside the prefix. The result still
requires the native validator; packaging is not proof of ABI compatibility.

After `make check-pkg check-pkg-plan`, use `tools/pkg-publish.py` with the
existing repository's `current/i386` directory, the encrypted signing key
(outside git), and a new output directory. Pass `--trusted-key` pointing to
the bundled public key, `--verifier build/i386/pkgverify-host` and
`--planner build/i386/pkgplan-host`. `--add name version archive` adds a new
package without replacing existing records; repeat `--add` to publish multiple new names in one generation, or omit it to renew the index.
The tool verifies the previous signature even when the index has expired,
checks all referenced archives, advances the generation by one, signs the
new index, and validates every archive using the native host validator.
It writes a complete new snapshot, not the live repository. Publish immutable
archives and the new index/signature together after reviewing the snapshot.
Do not run multiple publishers against the same generation concurrently.

`python3 tools/pkg-publish-test.py build/i386/pkgverify-host build/i386/pkgplan-host`
exercises deterministic packaging, invalid paths, signed addition, renewal,
wrong signing keys, atomic batches and archive tampering. An optional third argument is a
supported real desktop archive; it is installed, checked and removed in a
disposable host filesystem. The separate [desktop package guide](desktop.md)
describes the manual dependency order.
