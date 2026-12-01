# Stability update 18: network and kernel hardening

Development baseline: Update 17, including the WPrefs and TinyX hotfixes.
This update targets `current` and does not qualify or promote `stable`.

## Changes

- Replace predictable TCP initial sequences and automatic TCP/UDP ports
  with bounded selection using the trusted kernel random generator. Do
  not create new TCP state or automatically bind UDP on entropy failure.
- Randomize external ICMP probe identifiers/cookies and DHCP transaction
  IDs when entropy is available. Preserve the DHCP bootstrap path.
- Reject malformed frame lengths, invalid Ethernet sources, self-originated
  external IPv4 sources and invalid on-subnet host sources. Do not overwrite
  a live ARP mapping with an unsolicited conflicting request. ARP remains
  unauthenticated; these are input checks, not spoofing-proof networking.
- Add a default-enabled, bounded IPv4 flow filter, native `pfctl`, versioned
  control ABI, `/etc/pf.conf` and install/SDK manifests. See [firewall](firewall.md)
  for precise policy, state semantics and exclusions.
- Clear the saved kernel stack pointer and unused segment padding when
  exporting a user trap frame in a core dump. Preserve its format/version.

## Verification and limitations

Targeted host tests exercise entropy failure, active/passive TCP, UDP
reply tuples and timeout/capacity, malformed Ethernet input, ARP conflicts,
DHCP bootstrap, rule replacement and validation, root-only checked control
and register export. The kernel filter is not a full PF implementation and
has not received independent security review. See the accompanying testing
notes for the executed regression and build results. Native QEMU, physical
hardware and full release-image tests are required before stable promotion.
The prior installer serial redraw and unexpected X server recovery issues
remain open. This is not a claim that all security defects are fixed.
