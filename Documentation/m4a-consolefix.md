# 0.6.1 — console repair

M4a-console booted successfully with a VBE 1024x768x24 framebuffer on the
maintainer's QEMU instance, but the visual rendering was reported broken.
Without a screenshot, the exact cause remains unconfirmed.

* Try Bochs/SeaBIOS 32-bit modes 0x144, 0x143, 0x142 before the respective
  standard 24-bit alternatives. Mode information is cleared before each BIOS
  query; 24-bit and VGA fallback remain available.
* Respect nonzero VBE linear pitch and linear RGB mask fields; reject invalid
  layouts. Log the actual pitch. Aligned 32-bit pixels use a single store
  and initialize the unused byte. All mappings remain supervisor-only/NX.
* Regenerate the existing 10x20 ASCII bitmap using area coverage instead of
  point sampling, preserving the Spleen license and 10x20 cell dimensions.
* Delay wrapping at the right edge until the next printable character.
  CR/LF, scrolling and backspace cancel or consume the pending wrap correctly.
* The bootstrap shell displays `# `, without a hostname or p9 prefix. No
  accounts or credential management are implemented yet; this prompt is not
  proof of a root UID. The existing genuine pksh fork already chooses # or $
  using geteuid() once native credentials and libc are available.

Run `make check`, then `P9_REQUIRE_FB=1 make smoke`. Host tests exercise
both depths, VBE linear pitch/masks, padding bounds, wrap and scroll.
Visual verification in the QEMU graphical window is still required.
