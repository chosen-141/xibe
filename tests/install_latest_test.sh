#!/bin/sh
# Keep the GitHub response order, including during the rolling release window.
set -eu
installer=$(cd "$(dirname "$0")/.." && pwd)/install.sh
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
mkdir "$root/tools"
cat >"$root/tools/uname" <<'UNAME'
#!/bin/sh
case "$1" in -s) echo Linux ;; -m) echo x86_64 ;; esac
UNAME
cat >"$root/tools/curl" <<'CURL'
#!/bin/sh
set -eu
case "$2" in
    https://api.github.com/*) cat "$HOME/releases" ;;
    */SHA256SUMS)
        test "${2%/*}" = "$(cat "$HOME/selected")" || exit 1
        echo "$DIGEST  $(cat "$HOME/asset")" >"$4" ;;
    *) echo "${2%/*}" >"$HOME/selected"; echo "${2##*/}" >"$HOME/asset"
       cp "$HOME/payload" "$4" ;;
esac
CURL
chmod +x "$root/tools/"*
export PATH="$root/tools:$PATH" HOME="$root"
printf '#!/bin/sh\necho xibe fixture\n' >"$root/payload"
DIGEST=$(sha256sum "$root/payload" | cut -d' ' -f1)
export DIGEST
release() {
    dir="https://github.com/xibe-ai/xibe/releases/download/$1"
    printf '{"tag_name":"%s","assets":[{"browser_download_url":"%s/%s"},{"browser_download_url":"%s/SHA256SUMS"}]}' "$1" "$dir" "$2" "$dir"
}
expect_release() {
    printf '[%s,%s]' "$(release "$1" "$2")" "$(release "$3" "$4")" >"$root/releases"
    sh "$installer" --prefix "$root/out" >"$root/log"
    grep -q 'checksum verified' "$root/log"
    selected=$(cat "$root/selected")
    test "${selected##*/}" = "$5" || { echo "expected $5, got $selected" >&2; exit 1; }
}
expect_release v0.10.0 xibe-linux-x86_64 v0.9.99 xibe-linux-x86_64 v0.10.0
expect_release v2 xibe-linux-amd64 v1 xibe-linux-x86_64 v2
expect_release v2 xibe-linux-aarch64 v1 agentty-1-linux-x86_64 v1
expect_release v2 xibe-linux-x86_64.rpm v1 xibe-linux-x86_64 v1
