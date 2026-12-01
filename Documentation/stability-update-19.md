# Update 19: PKSH modernization

Baseline: Update 18 (`9ab46971`). The original `usr/bin/pksh.c` and
`usr/shell/` interpreter remain the default; no kernel ABI changes are
needed. The separate optional oksh 7.9 executable remains available.

## Implementation

- Nested command substitution uses a pipe and a bounded capture buffer;
  parse failures, binary output and overflow are rejected. Expansions
  occur once before dispatch. Assignment-only substitution status is
  preserved. Positional arguments and the background pid are tracked.
- IFS field splitting preserves quote provenance, empty nonwhitespace
  fields and quoted positional arguments. Startup resets inherited IFS.
  Pathname expansion is component-wise, sorted and bounded; unmatched
  patterns remain literal, implicit dotfiles are excluded, and `set -f`
  disables expansion.
- Saved descriptors are close-on-exec and their flags are restored.
  Failed redirections restore previous descriptors, including when an
  intermediate save fails. Pipe setup checks failures and waits retry
  interruption. Completed background status is cached in the bounded
  job table. `wait`, `set --`, `shift`, `read -r` and `cd -` are supported.
- Script reads grow on demand, retry interruption and reject NUL input.
  The shell refuses mismatched real and effective credentials. History
  entries allocate only their actual size; failed history loading disables
  append. The editor adds transpose, clear, prefix recall, last-word
  insertion and metacharacter-escaped simple-token completion.

## Upstream provenance

The supplied oksh 7.9 source was compared with the vendored tree.
Selected behavior is adapted from `eval.c` (IFS states and patterns),
`io.c` (close-on-exec descriptor saves), `edit.c` (longest common prefix),
`emacs.c` (transpose and history word insertion), and `main.c` (IFS reset).
The original interpreter is retained; these are bounded adaptations,
not a wholesale merge of upstream's parser or editor. Source notices
and the vendored upstream license remain in the tree.

## Limits

Script input is limited to 256 KiB, expanded words and captured output to
2047 bytes, argument vectors to 32 entries, nested substitution to eight,
and pathname traversal to 32 components and 32768 directory entries per
expansion. Capture failure terminates the direct worker, not necessarily
all descendants. Completion handles a simple unquoted token at line end;
Ctrl-R is prefix recall rather than an incremental search interface.
History is plaintext. General Korn shell grammar, arithmetic, functions,
arrays, aliases, here documents, full traps and vi editing remain outside
this increment. Job status retention is bounded; globbing is not a
filesystem snapshot. This is not a security audit.

## Verification

Host editor, prompt, history, tilde and 78 interpreter tests passed,
including the installed smoke script through host ABI adapters. All 78
interpreter tests also passed with undefined-behavior instrumentation.
The native default i386 shell linked successfully. Run the installed
smoke script, console and xterm job-control checks, and wider system
regressions in QEMU and on the ThinkPad before promotion to stable.

Both default and legacy-filesystem build configurations linked PKSH;
`check-oksh` also built the optional native shell. The twelve host targets
`check-pksh`, `check-pksh-tilde`, `check-pksh-interpreter`,
`check-installer-sets`, `check-new-userland`, `check-signal-restart`,
`check-exec-security`, `check-firewall`, `check-sandbox`, `check-resource`,
`check-xsession` and `check-oksh` passed. The X session parser test now
links the substitution scanner. Installer fixtures include the smoke
script in the mandatory base set. The i386 PKSH static BSS changed from
275216 to 14384 bytes; text grew from 33156 to 47380 bytes. This is a
static binary measurement, not a guest working-set measurement. QEMU
and e2fsprogs were unavailable in the development environment; full
release image creation and native runtime tests remain unverified.
