# Coding style

Follow the surrounding code and keep changes small. Prefer clear names,
explicit error handling and bounded operations over clever abstractions.

In Project9-authored code, use comments only when they explain an invariant,
a hardware requirement, a non-obvious compatibility decision or a limitation.
Use lowercase prose without punctuation. Keep identifiers and literal values
exact where they are essential to the explanation, or put the details in the
documentation instead. Do not narrate each statement, add banners, or leave
obsolete migration instructions in comments.

```c
/* keep the journal durable before overwriting home blocks */
```

The comment convention does not apply to copyright or license notices,
upstream comments, generated files, or syntax required by a tool. Preserve
these verbatim unless a functional upstream change requires editing them.
Do not reformat imported code merely to match local style.

Document changes to on-disk formats, ABI, security assumptions and supported
hardware in the appropriate subsystem document. Test both the error path and
the successful path. Keep warnings enabled for native code.
