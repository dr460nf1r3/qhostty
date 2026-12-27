#!/usr/bin/env bash
# Prints the text of a Qhostty release: the version of Ghostty and what is new
# since the previous Qhostty tag.
#
#   qhostty-release-notes.sh TAG [COMMIT]
#
# COMMIT is for a tag that does not exist yet. The Qhostty tags and the commits
# of Ghostty must be in the repository.
set -euo pipefail

tag=${1:?the tag is missing}
commit=${2:-$tag}
upstream=https://github.com/ghostty-org/ghostty

upstream_tag() {
  local version=${1%-qhostty*}
  echo "v${version#v}"
}

# The subjects of the fork commits, oldest first.
subjects() {
  local base
  base=$(upstream_tag "$1")
  if ! git rev-parse -q --verify "refs/upstream-tags/$base" > /dev/null; then
    git fetch -q --no-tags "$upstream.git" "refs/tags/$base:refs/upstream-tags/$base"
  fi
  git log --reverse --format=%s "refs/upstream-tags/$base..$2"
}

# The first tag has the old name v1.4.0-qhostty.
previous=$({ git tag -l '*-qhostty*'; echo "$tag"; } | sort -u |
  sed -E 's/.*/& &/; s/^v//; s/^([^ ]*-qhostty) /\10 /' | sort -V |
  awk -v tag="$tag" '$2 == tag { print last } { last = $2 }')

ghostty=$(upstream_tag "$tag")
echo "Based on Ghostty [$ghostty]($upstream/releases/tag/$ghostty)."
[ -n "$previous" ] || exit 0

# The hashes change with each version of Ghostty, but the subjects do not.
# Commits without an effect on users are left out.
new=$(subjects "$tag" "$commit" |
  { grep -vxFf <(subjects "$previous" "$previous") || true; } |
  { grep -vE '^(docs|ci|nix|site|build|packaging|refactor|pkg[^:]*):|\btests?\b|KDE container' || true; } |
  sed -E 's/^[a-z0-9_,/-]+: //; s/^./\U&/; s/^/- /')
echo
if [ -n "$new" ]; then
  echo "New since $previous:"
  echo
  echo "$new"
else
  echo "Qhostty itself has no new features since $previous."
fi
