# distribution

`make release-sets` builds eight archives in `build/sets` with a sha256 manifest

| set | contents |
| --- | --- |
| base | native commands libraries and base directory tree |
| etc | base configuration |
| man | preformatted manual pages |
| xbase | x clients libraries and headers |
| xfont | bitmap font sources and index with upstream licenses |
| xserv | tinyx server binary |
| xshare | x session configuration and shared files |
| kern | kernel elf and raw bios bootstrap artifacts |

archive members use paths relative to the root directory and numeric owner zero

these sets are release artifacts only the ram installer still copies a prepared image and does not extract sets

the included bitmap fonts are also compiled into tinyx the separate font set does not add filesystem font loading or solve locale fontset warnings by itself

`make check-sets` checks file ownership and reproducible archive output

`make native-pager` builds man and less `make check-pager` checks redirected input and output
