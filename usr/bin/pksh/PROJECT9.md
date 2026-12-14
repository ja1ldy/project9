# pksh — Project9 Korn shell

Forked from the supplied oksh 7.9 snapshot, Git archive revision
15f69e430e27eebee4dd9eb5c1fd570804ab15bd. Original authors, notices,
manuals and source files are preserved. The default executable is `ksh`;
`PKSH_VERSION` identifies the fork and `KSH_VERSION` retains the upstream
Korn shell compatibility value. The default prompt is the conventional `$ `
or `# `. The optional OpenBSD pledge calls and configure probe are omitted;
privilege handling, restricted shell, parser, emacs/vi editing, history,
signals and job control are retained.

Host build for testing (not a Project9 binary):

    sh configure --enable-ksh --bindir=/bin --mandir=/usr/share/man --disable-curses
    make
    make DESTDIR=/path/to/staging install

Do not install this Linux-linked executable into the Project9 image.
Native build requires a working POSIX libc, file descriptors and VFS,
process creation/exec/wait, pipes, signals, termios/ioctl, process groups,
terminal foreground group control, credentials, memory allocation and
clock APIs. The current bootstrap shell remains the guest executable.
