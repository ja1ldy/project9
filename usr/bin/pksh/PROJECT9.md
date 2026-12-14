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
Native build: `make native-pksh` from the project root. This compiles and
links the genuine shell against the Project9 headers and archives and
installs `/bin/ksh` in the staging root. `make run-pksh` and
`make smoke-pksh` use a separate test image. The bootstrap `/bin/sh`
remains the default until native runtime verification passes.
