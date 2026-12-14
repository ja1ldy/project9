# 0.6.2 — console polish

Based on the maintainer-verified 0.6.1 framebuffer console.

- Replace the framebuffer underline cursor with a full-cell inverted 10x20
  block. Blank cells display a solid block; nonblank cells remain readable.
  Moving the cursor restores the original glyph. No font or mode changes.
- Add exactly two blank lines before the bootstrap shell banner on both the
  graphical and serial console. The prompt remains `# `.
- Retain VGA fallback (hardware cursor unchanged), serial output, and
  existing security and memory policies.

`make check` tests both pixel depths, cursor inversion/restoration, bounds,
scrolling and the shell banner. `P9_REQUIRE_FB=1 make smoke` verifies the
serial banner spacing and VBE attach in QEMU. Visual verification remains
necessary; no native user accounts or native pksh are introduced here.
