#!/bin/sh
# Stub platform discovery and release transport, but run the installer end to end.
set -eu
installer=$(cd "$(dirname "$0")/.." && pwd)/install.sh
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
mkdir "$root/tools"
cat >"$root/tools/uname" <<'UNAME'
#!/bin/sh
case "$1" in
    -s) echo "$OS" ;;
    -m) echo "$ARCH" ;;
esac
UNAME
cat >"$root/tools/curl" <<'CURL'
#!/bin/sh
set -eu
case "$2" in
    */releases/*/xibe-linux-i686) cp "$HOME/payload" "$4" ;;
    */releases/*/SHA256SUMS) echo "$DIGEST  xibe-linux-i686" >"$4" ;;
    *) exit 1 ;;
esac
CURL
chmod +x "$root/tools/"*
export PATH="$root/tools:$PATH" HOME="$root" OS=Linux ARCH=i686
printf '#!/bin/sh\necho xibe 0.9.83\n' >"$root/payload"
DIGEST=$(sha256sum "$root/payload" | cut -d' ' -f1)
export DIGEST
sh "$installer" --prefix "$root/out"
cmp "$root/payload" "$root/out/bin/xibe"
test "$("$root/out/bin/xibe" --version)" = 'xibe 0.9.83'
for OS in Darwin MINGW64_NT; do
    if sh "$installer" --prefix "$root/other" >"$root/log" 2>&1; then exit 1; fi
    grep -q 'unsupported arch' "$root/log"
done
