# AI-assisted development

Project9 has used AI assistance for implementation, debugging, tests and
documentation. This does not change the licensing obligations of imported code
or the responsibility of maintainers for what is merged.

AI-assisted patches are welcome when the contributor understands the code,
can explain the design, and has reviewed and tested the result. Disclose
substantial AI assistance in the contribution description. Do not claim that
an AI-generated patch was tested unless the tests were actually run. Record
unverified behavior and remaining limitations explicitly.

Do not accept generated code that cannot be maintained, broad warning
suppression, invented test results, or unverified claims of security. Review
memory safety, integer conversions, resource lifetimes, permission checks and
failure paths with particular care in kernel and privileged code. Keep
regression tests that protect fixes, regardless of how they were authored.

Do not send passwords, tokens, private keys, entropy seeds, personal data or
unpublished third-party code to AI services without authorization. Check the
provenance and license of proposed code; preserve upstream notices. AI tools
are not authorship or licensing authorities. Maintainers decide whether a
contribution is suitable for the tree.
