#!/bin/sh
# An incompatible download and a failed source fallback must leave xibe usable.
set -eu
installer=$(cd "$(dirname "$0")/.." && pwd)/install.sh
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
mkdir -p "$root/tools" "$root/old install/bin" "$root/scratch"
export HOME="$root" TMPDIR="$root/scratch" PATH="$root/tools:$PATH"
out="$root/old install"
cat >"$root/tools/curl" <<'CURL'
#!/bin/sh
set -eu
case "$2" in
    */SHA256SUMS) echo "$DIGEST  xibe-linux-x86_64" >"$4" ;;
    */xibe-linux-x86_64) cp "$HOME/download" "$4" ;;
    *) exit 1 ;;
esac
CURL
cat >"$root/tools/uname" <<'UNAME'
#!/bin/sh
case "$1" in -s) echo Linux ;; -m) echo x86_64 ;; esac
UNAME
printf '#!/bin/sh\nexit 1\n' >"$root/tools/git"
printf '#!/bin/sh\nexit 1\n' >"$root/tools/cmake"
chmod +x "$root/tools/"*
printf '#!/bin/sh\necho xibe old\n' >"$out/bin/xibe"
chmod +x "$out/bin/xibe"
run() {
    DIGEST=$(sha256sum "$root/download" | cut -d' ' -f1)
    export DIGEST
    sh "$installer" --prefix "$out"
}
for message in 'exit 1' 'echo xibe broken; exit 1'; do
    printf '#!/bin/sh\n%s\n' "$message" >"$root/download"
    if run; then echo "accepted failed version probe" >&2; exit 1; fi
    test -x "$out/bin/xibe" || { echo "lost working executable" >&2; exit 1; }
    test "$("$out/bin/xibe" --version)" = 'xibe old'
    test "$(ls -A "$out/bin")" = xibe
done
# A fallback build is also a candidate. A successful compiler exit alone
# does not prove that the replacement will run.
printf '#!/bin/sh\nexit 0\n' >"$root/tools/git"
cat >"$root/tools/cmake" <<'BUILD'
#!/bin/sh
set -eu
if [ "$1" = -S ]; then
    mkdir -p "$4"
else
    cp "$HOME/built" "$2/xibe"
    chmod +x "$2/xibe"
fi
BUILD
printf '#!/bin/sh\nexit 1\n' >"$root/built"
if run; then echo "accepted broken source build" >&2; exit 1; fi
test "$("$out/bin/xibe" --version)" = 'xibe old'
printf '#!/bin/sh\necho xibe rebuilt\n' >"$root/built"
run
test "$("$out/bin/xibe" --version)" = 'xibe rebuilt'
printf '#!/bin/sh\necho xibe new\necho log: ignored\n' >"$root/download"
run
test "$("$out/bin/xibe" --version | head -n1)" = 'xibe new'
test -x "$out/bin/agentty"
