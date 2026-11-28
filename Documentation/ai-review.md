# Review of AI-assisted changes

Use the same review process as for other changes. Establish the source revision
and reproduce the issue. Inspect the diff for unrelated changes and verify the
ABI, ownership, bounds and failure handling. Compile with warnings enabled,
run focused tests and exercise affected behavior in a guest. For changes to
storage, test on disposable media and include recovery checks. For privileged
changes, include negative authorization tests. Record what was actually tested
and what remains unverified.

See [the project AI policy](../AI-POLICY.md).
