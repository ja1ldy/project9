# Contributing

Keep patches focused on one issue. Explain the problem, the design choice,
and how the change was tested. Report the compiler version, target,
configuration and relevant hardware when reporting a build or boot failure.
Use disposable images for storage and installer testing.

See [STYLE.md](STYLE.md) for local conventions and [AI-POLICY.md](AI-POLICY.md)
for AI-assisted contributions. New Project9 contributions are under ISC;
imported code retains its original license and attribution. Include the
upstream source and license when importing or adapting code.

Run relevant host tests and a fresh build. Kernel, filesystem, bootloader and
credential changes require guest tests as well; host tests are not a substitute.
Do not submit build products, disk images, host-specific configuration, secrets,
logs or generated caches. Keep reproducible regression tests with the source.
See [the testing guide](Documentation/testing.md).
