# Studio README ownership

The root README is owned by Blueprint Studio. Its canonical copy is `docs/blueprint-studio/README.md`; edit that copy first, then run `bash .github/scripts/sync-studio-readme.sh --sync`. The canonical copy is stored as a recovery source with root-relative link context. The root README is the public, rendered document.

`README-UPSTREAM.md` must be a byte-for-byte copy of the original Nexgen Redux README at the most recent upstream ancestor of the branch. Do not manually rewrite it. Upstream's images, docs and credit remain intact.

When merging upstream:
1. Fetch and merge the upstream revision. If Git reports a README conflict, retain Studio's canonical source rather than taking upstream's README as the root. During the merge, `git checkout --ours README.md` is appropriate only when the current branch is the Studio branch.
2. Run the sync script to restore the canonical root README and update the upstream archive, then stage the two README files. Before a merge commit exists, the merge base still reflects the prior HEAD; run the script again after the merge commit to capture the newly integrated upstream README.
3. Keep the generated illustration assets under `docs/blueprint-studio/art/`; identify them as concept art rather than current editor screenshots.
4. Run the README protection check. Upstream integration CI regenerates the root README and archive before native verification; the independent guard rejects branding drift on main and development PRs. A merge conflict itself must be resolved before CI can run. Do not replace the canonical copy when integrating upstream.

Future stable promotions carry this policy and the Studio artwork forward. Existing published tags and numbered beta branches are not rewritten for documentation changes.

The numbered beta release workflow also verifies the README and upstream archive before platform builds. This check does not alter existing releases.

Public Studio documentation uses the full product name **Nexgen Redux**, never the standalone shorthand. The canonical README check enforces this spelling for standalone capitalized product mentions. The upstream archive remains byte-for-byte original, and technical names and links remain unchanged.
