#!/usr/bin/env bash
# Prints latest.json, which installed copies read from the newest GitHub release to find an update:
# its version, and each platform's zip with its SHA-256.
#   scripts/release_manifest.sh <folder with the zips> <version> <address the zips are served at>
set -euo pipefail
if [ $# -ne 3 ]; then
    echo "usage: $0 <folder with the zips> <version> <base url>" >&2
    exit 2
fi
dist=$1 version=$2 base=$3

entry() {  # <target> <zip>
    local sha
    sha=$(sha256sum "$dist/$2" | cut -d' ' -f1)
    printf '    "%s": {\n      "url": "%s",\n      "sha256": "%s"\n    }' "$1" "$base/$2" "$sha"
}

windows=$(entry windows-x86_64 "AgentDesk-$version-win-x64.zip")
macos=$(entry darwin-aarch64 "AgentDesk-$version-macos-arm64.zip")
printf '{\n  "version": "%s",\n  "targets": {\n%s,\n%s\n  }\n}\n' "$version" "$windows" "$macos"
