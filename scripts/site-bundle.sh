#!/bin/bash
#
# Pack and publish the site bundle: the built docs and web demo that
# benmandrew.com embeds. The layout and the release that holds it are a
# contract with the site's build; docs/site-bundle.md describes both.
#
# Usage:
#   site-bundle.sh pack <docs-dir> <site-dir> <out-dir> <sha>
#       Write <out-dir>/bundle-<sha>.tar.gz from the docs HTML and the staged
#       site, and print its path.
#   site-bundle.sh publish <tarball> <sha>
#       Upload the tarball to the site-bundle release, move bundle.sha to it
#       if <sha> is still the head of main, and delete old tarballs.
#
# publish needs gh, authenticated with contents: write, and GH_REPO set to
# owner/name.
set -euo pipefail

TAG="site-bundle"
KEEP=5

pack() {
    local docs=$1 site=$2 out=$3 sha=$4
    if [ ! -f "$docs/index.html" ]; then
        echo "error: $docs/index.html missing; the docs build did not run" >&2
        exit 1
    fi
    for f in index.html wasm/bfc.wasm; do
        if [ ! -f "$site/$f" ]; then
            echo "error: $site/$f missing; the site or wasm build did not run" >&2
            exit 1
        fi
    done

    local stage
    stage=$(mktemp -d)
    mkdir -p "$stage/docs" "$stage/site" "$out"
    cp -R "$docs/." "$stage/docs/"
    cp -R "$site/." "$stage/site/"

    # Fixed order, owner, mode and mtime, so the same files give the same
    # bytes. The mtime is the commit's, not the clock's.
    local tarball="$out/bundle-$sha.tar.gz"
    local mtime
    mtime=$(git log -1 --format=%ct "$sha" 2>/dev/null || echo 0)
    tar -C "$stage" --sort=name --owner=0 --group=0 --numeric-owner \
        --mode=u=rwX,go=rX --mtime="@$mtime" -cf - docs site |
        gzip -9n >"$tarball"
    rm -rf "$stage"
    echo "$tarball"
}

# Print the SHA-256 of a release asset, downloading it.
asset_sha256() {
    local name=$1 dir
    dir=$(mktemp -d)
    gh release download "$TAG" --pattern "$name" --dir "$dir"
    sha256sum "$dir/$name" | cut -d' ' -f1
    rm -rf "$dir"
}

publish() {
    local tarball=$1 sha=$2 name
    name=$(basename "$tarball")

    if ! gh release view "$TAG" >/dev/null 2>&1; then
        gh release create "$TAG" --prerelease --latest=false \
            --target "$sha" --title "Site bundle" \
            --notes "Built docs and web demo for benmandrew.com. \
bundle.sha names the newest bundle; see docs/site-bundle.md."
    fi

    local assets
    assets=$(gh release view "$TAG" --json assets --jq '.assets[].name')

    # A published tarball is never replaced: a reader may be downloading it,
    # and bundle.sha may already carry its hash. A re-run of the same commit
    # reuses it.
    local digest
    if grep -qxF "$name" <<<"$assets"; then
        echo "$name already published; reusing it"
        digest=$(asset_sha256 "$name")
    else
        gh release upload "$TAG" "$tarball"
        digest=$(sha256sum "$tarball" | cut -d' ' -f1)
    fi

    # Move the pointer only if this commit is still the head of main, so a
    # slow run never points the site back at an older bundle.
    local head
    head=$(gh api "repos/$GH_REPO/git/ref/heads/main" --jq .object.sha)
    if [ "$head" = "$sha" ]; then
        local dir
        dir=$(mktemp -d)
        echo "$sha $digest" >"$dir/bundle.sha"
        gh release upload "$TAG" "$dir/bundle.sha" --clobber
        rm -rf "$dir"
        echo "bundle.sha -> $sha $digest"
    else
        echo "main has moved to $head; leaving bundle.sha as it is"
    fi

    # Keep the newest $KEEP tarballs, and always the one bundle.sha names.
    # bundle.sha is missing only if no run has yet published from the head.
    local current="" pointer
    if pointer=$(gh release download "$TAG" --pattern bundle.sha --output -); then
        current=$(cut -d' ' -f1 <<<"$pointer")
    fi
    gh release view "$TAG" --json assets \
        --jq '.assets | map(select(.name | test("^bundle-[0-9a-f]{40}\\.tar\\.gz$")))
              | sort_by(.createdAt) | reverse | .[].name' |
        tail -n +$((KEEP + 1)) |
        while read -r old; do
            if [ "$old" = "bundle-$current.tar.gz" ]; then
                continue
            fi
            echo "deleting $old"
            gh release delete-asset "$TAG" "$old" --yes
        done
}

case "${1:-}" in
    pack)
        shift
        pack "$@"
        ;;
    publish)
        shift
        publish "$@"
        ;;
    *)
        echo "usage: $0 pack <docs-dir> <site-dir> <out-dir> <sha>" >&2
        echo "       $0 publish <tarball> <sha>" >&2
        exit 2
        ;;
esac
