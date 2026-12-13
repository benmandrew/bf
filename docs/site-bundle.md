# Site bundle

The *site bundle* is one tarball holding bf's built application programming
interface (API) documentation and the web demo compiled to WebAssembly.
Continuous integration (CI) publishes it for benmandrew.com, whose build
downloads it and no longer builds bf itself. The site embeds the documentation
at `/docs/bf/` and the demo at `/bf-compiler/`, then adds its own back-link and
social tags. This document is the contract between this repository and the
site's build in `me/site`.

## Release and assets

Bundles live on one long-lived GitHub *prerelease* with the tag `site-bundle`.
The release is never deleted. It holds two kinds of asset.

- `bundle-<sha>.tar.gz` is a bundle, where `<sha>` is the full 40-character
  hexadecimal commit hash.
- `bundle.sha` is one line, `<sha> <sha256>`, naming the newest bundle. The
  `<sha256>` field is the hexadecimal Secure Hash Algorithm 256 (SHA-256) digest
  of that tarball.

Both assets have fixed uniform resource locators (URLs):

```
https://github.com/benmandrew/bf/releases/download/site-bundle/bundle.sha
https://github.com/benmandrew/bf/releases/download/site-bundle/bundle-<sha>.tar.gz
```

## Tarball layout

The tarball has two top-level directories.

- `docs/` holds the contents of `build/docs/html/`, the Sphinx and Doxygen
  HyperText Markup Language (HTML) output. Its entry point is `docs/index.html`.
- `site/` holds the contents of `build/site/`, the output of the `site` CMake
  target. It always contains `site/index.html` and `site/wasm/bfc.wasm`.

Packing checks for `docs/index.html`, `site/index.html` and `site/wasm/bfc.wasm`
and fails if any is missing. Packing is also *reproducible*. Entries are sorted,
owned by user and group 0, given fixed modes and stamped with the commit time,
and `gzip -n` omits its own timestamp. The same files therefore give the same
bytes.

## Publishing

The `site-bundle` job in `.github/workflows/ci.yml` publishes each bundle. It
runs only on a push to `main`, and only after the `fmt`, `lint`, `docs`, `test`
and `wasm` jobs have all passed. The `wasm` job includes the *parity check* of
WebAssembly output against native `bfc`. The publish job packs the `docs-html`
and `site` artifacts those jobs uploaded, so the bundle holds the same files the
checks ran on. Publishes run one at a time in the *concurrency group*
`site-bundle`, and a running publish is never cancelled. A publish that is
still waiting is cancelled when a newer one queues behind it, because GitHub
keeps only one pending job per group. The newer bundle supersedes it.

Each publish takes three steps in order.

1. Upload `bundle-<sha>.tar.gz`. A published tarball is never replaced, so a
   re-run for the same commit reuses the existing asset and its hash.
2. Move `bundle.sha` to the new tarball, but only if the commit is still the
   head of `main` after the upload. An older run can never point the site back
   at an older bundle.
3. Delete old tarballs, as described under retention below.

The logic lives in `scripts/site-bundle.sh`, in its `pack` and `publish`
subcommands. Each tarball also carries a GitHub *build-provenance attestation*,
which `gh attestation verify bundle-<sha>.tar.gz --repo benmandrew/bf` checks.

## Retention

The newest 5 tarballs are kept and older ones are deleted. The tarball that
`bundle.sha` names is never deleted, even when it falls outside the newest 5.

## Reading the bundle

A reader follows three rules.

- **Take the commit from `bundle.sha`.** Never take it from `git ls-remote`,
  which shows a commit before its bundle exists. `bundle.sha` can lag `main`,
  and a commit whose checks failed has no bundle and is never named.
- **Check the hash before unpacking.** Compare the tarball's SHA-256 against
  the digest in `bundle.sha`, and stop on a mismatch.
- **Treat a failed fetch of `bundle.sha` as transient.** `gh release upload
  --clobber` deletes and re-uploads it, so for a moment it can return 404. Keep
  the last good bundle and try again on the next build.

## Changing the contract

The layout and URLs are what `scripts/projects/bf.sh` in `me/site` relies on.
Changing either breaks the site's build, so change that script in step. The
site sees only these paths and the one line in `bundle.sha`, so those are the
parts of this repository that have to hold still.
