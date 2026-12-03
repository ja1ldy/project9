<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Commands and shell

The default login profile sets `PATH` to `/bin:/usr/bin:/usr/X11/bin:/usr/local/bin`. Add directories to `PATH` or use a command
name with a slash, such as `./name`. The shell supports quotes, variables,
pipelines, file and descriptor redirection, conditional lists, scripts,
and background jobs. See the [v0.3 shell notes](history/v0.3.md#use-the-shell) or
run `man pksh` in the guest. pksh is the default login shell; `/bin/sh`
is a compatibility link. The interactive prompt is `#` (root) or `$`.
Use Left/Right for cursor movement, Up/Down for the last 64 nonempty input lines,
Home/End to move to the ends, and Backspace/Delete to edit. History retains the last 64 commands across sessions when the private
history file is available. Ctrl+D on an empty line exits. Ctrl+K kills text
from the cursor to the end of the line; Ctrl+Y inserts the last killed text.
Alt+B and Alt+F move backward and forward by a word. Ctrl+W and
Alt+Backspace kill the preceding word; Alt+D kills the following word.
The same bindings accept Escape followed by the letter or Backspace.
Ctrl+T transposes characters, Ctrl+L clears the screen, Ctrl+R recalls
a matching history prefix, and Alt+. or Alt+_ inserts the last
whitespace-delimited history word. Tab completes a simple unquoted
token at the end of a line. History entries use bounded dynamic storage.

The original interpreter now supports nested `$(...)`, IFS field splitting,
`$@`, `$*`, `$!`, `set --`, `shift`, `wait`, `read -r`, `cd -` and
pathname patterns (`*`, `?`, brackets); `set -f` disables globbing.
See [Update 19](stability-update-19.md) for limits and test instructions.

| Added command | Usage |
| --- | --- |
| `basename` | `basename path [suffix]` |
| `cmp` | `cmp file1 file2` reports the first differing byte or an early EOF |
| `dirname` | `dirname path` |
| `rmdir` | `rmdir dir ...` removes empty directories |
| `seq` | `seq [first] last` prints nonnegative integers |
| `sleep` | `sleep seconds` waits in seconds. `sleep -t ticks` accepts kernel clock ticks |
| `sort` | `sort [-r] [file]` sorts bytewise in memory. Reads stdin by default. |
| `stat` | `stat file ...` shows inode metadata including owner, group and mode |
| `tee` | `tee [-a] [file ...]` copies stdin to stdout and each file |
| `tr` | `tr set1 set2` translates bytes, with ranges like `a-z`. `tr -d set` deletes bytes. |
| `uniq` | `uniq [-c] [file]` collapses adjacent duplicates, optionally printing counts |
| `yes` | `yes [word ...]` repeats a line until interrupted or its pipe closes |

`sort` and `uniq` accept text lines of up to 4,095 bytes. `cp` truncates an
existing destination after checking for a same-inode copy. `pwd` obtains
the path directly from the kernel without changing directory. `>` truncates
an existing regular file and `>>` appends. The original tools can still
use `exit()`. New tools can pass an exit code through `exitstatus()`.
Use `ls -l` for modes and numeric ownership. See
[chmod(1)](man/chmod.1) and [chown(1)](man/chown.1) to change them.

Existing utility families remain available, including `cat`, `echo`,
`grep`, `head`, `tail`, `wc`, `ls`, `mkdir`, `rm`, `ln`, `mv`, `cp`,
`touch`, `clear`, `free`, `ps`, `kill`, `uptime`, `hostname` and the
account commands.

The native `pfetch` adaptation uses the exact supplied ASCII logo and
reports live system data with no external programs. `pfetch -l` writes the
original logo bytes. The upstream script uses shell constructs not yet
supported by the native pksh parser; this adaptation does not claim full
upstream configuration compatibility. The original pfetch license is
installed with the logo.

Additional tools: `rev`, `expand`, `fold`, `comm`, `which`, and `tty`.
The text tools operate on bytes in the base system's single-byte locale.
See their manual pages for supported options.

`pkgfetch` retrieves bounded HTTPS bodies into new files, and `pkgverify`
verifies detached signed repository indexes. See [package infrastructure](packages.md)
for usage, trust provisioning and the planned package format. These are not
yet a package installer.
