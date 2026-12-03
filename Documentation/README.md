<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->
# Project9 documentation

Project9 is an experimental i386 Unix-like OS. Start with the task you want
to accomplish; the historical update notes are not the current user guide.

## Start here

| Task | Guide |
| --- | --- |
| Build, boot, log in and start X11 | [Quick start](quick-start.md) |
| Understand the boot menu and recovery options | [Boot](boot.md), [graphics](graphics.md) |
| Fix a failed boot, USB flash or networking test | [Troubleshooting](troubleshooting.md) |
| Configure or install the system | [Setup](setup.md), [installer](installer.md), [release](release.md) |
| Discover guest commands | [Userland](userland.md), [manual pages](man.md) |
| Contribute code | [Development](development.md), [contributing](../CONTRIBUTING.md) |

## User and administrator guides

- **Hardware and boot:** [hardware support](hardware.md), [boot options](boot.md),
  [graphics and display recovery](graphics.md), [terminal and job control](tty.md).
- **Networking:** [configuration and diagnosis](networking.md),
  [firewall](firewall.md), [entropy and TLS](entropy-tls.md),
  [package infrastructure](packages.md).
- **Storage:** [Ext2](ext2.md), [RockFS](rockfs.md),
  [native recovery](../NATIVE-RECOVERY.md), [stability and recovery](stability.md).
- **Accounts and security:** [accounts](accounts.md), [security limitations](../SECURITY.md),
  [pledge](pledge.md), [unveil](unveil.md).
- **Applications:** [desktop](desktop.md), [TinyX](tinyx.md),
  [Window Maker](windowmaker.md), [NetSurf](netsurf.md),
  [oksh](oksh.md), [ed](ed.md), [libc](libc.md).

## Developer reference

- [Design and constraints](design.md), [source and filesystem layout](layout.md),
  [driver source map](../drivers/README.md), [graphics memory](graphics-memory.md),
  [host tools](../tools/README.md),
  [development workflow and subsystem map](development.md).
- [Testing](testing.md), [build warnings](build-warnings.md),
  [benchmarks](benchmarks.md), [AI review](ai-review.md),
  [style](../STYLE.md), [AI policy](../AI-POLICY.md).
- [Kernel/user manuals](man.md); installed manual sources are under
  `rootfs/usr/share/man/`. Local source-level notes in `Documentation/man/`
  and component READMEs supplement the guest manuals.
- [License](../LICENSE) and notices in this directory; retain imported
  component notices when modifying or redistributing sources.

## Development history

The update notes describe the state and verification of each increment.
They may contain commands or limitations superseded by current guides.

| Series | Records |
| --- | --- |
| Graphics and integration | [22a](stability-update-22a.md), [22b](stability-update-22b.md), [22c firmware](stability-update-22c.md), [22c native](stability-update-22c-native.md), [22c integration](stability-update-22c-integration.md), [22d](stability-update-22d.md) |
| Kernel, shell and network | [21](stability-update-21.md), [20](stability-update-20.md), [19](stability-update-19.md), [18](stability-update-18.md) |
| Installer and filesystems | [17](stability-update-17.md), [16](stability-update-16.md), [15](stability-update-15.md), [14](stability-update-14.md), [13](stability-update-13.md) |
| Earlier stability | [12](stability-update-12.md), [11](stability-update-11.md), [10](stability-update-10.md), [9](stability-update-9.md), [8](stability-update-8.md), [7](stability-update-7.md), [6](stability-update-6.md), [5](stability-update-5.md), [4](stability-update-4.md), [3](stability-update-3.md), [2](stability-update-2.md), [1](stability-update-1.md) |
| Early releases | [Development update](development-update.md), [revisions 7–17](history/revisions-7-17.md), [v0.2](history/v0.2.md), [v0.3](history/v0.3.md), [v0.4a](history/v0.4a.md) |

When guides and historical notes disagree, use the current task guide and
check the corresponding code. Report outdated instructions along with the
source revision. See [testing](testing.md) before calling a feature qualified.
