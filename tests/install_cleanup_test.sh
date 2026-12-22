#!/bin/sh
# The source-build path should remove only directories allocated by this run.
set -eu
installer=$(cd "$(dirname "$0")/.." && pwd)/install.sh
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
mkdir "$root/tools" "$root/caller" "$root/temp" "$root/it's a temp dir"
printf '#!/bin/sh\nexit 1\n' >"$root/tools/git"
printf '#!/bin/sh\nexit 1\n' >"$root/tools/cmake"
chmod +x "$root/tools/git" "$root/tools/cmake"
export PATH="$root/tools:$PATH" HOME="$root"
# Restrict all scratch paths to the test directory, including the inherited one.
export tmp="$root/caller"
touch "$tmp/keep"
for scratch in "$root/temp" "$root/it's a temp dir"; do
    if TMPDIR="$scratch" sh "$installer" --build --prefix "$root/out"; then
        echo "unexpected build success" >&2
        exit 1
    fi
    test -f "$root/caller/keep" || { echo "caller directory disappeared" >&2; exit 1; }
    test -z "$(ls -A "$scratch")" || { echo "source tree leaked" >&2; exit 1; }
done
