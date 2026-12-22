#!/bin/sh
# Exercise real --branch resolution against a local Git remote. No network.
set -eu
installer=$(cd "$(dirname "$0")/.." && pwd)/install.sh
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
export HOME="$root" GIT_CONFIG_NOSYSTEM=1 GIT_ALLOW_PROTOCOL=file
mkdir "$root/tools"
git init -q -b master "$root/remote"
git config --global url."file://$root/remote".insteadOf https://github.com/xibe-ai/xibe.git
for version in 1.0.0 2.0.0; do
    echo "$version" >"$root/remote/version"
    git -C "$root/remote" add version
    git -C "$root/remote" -c user.name=fixture -c user.email=fixture@example.org commit -qm "$version"
    git -C "$root/remote" tag "v$version"
done
cat >"$root/tools/cmake" <<'BUILD'
#!/bin/sh
set -eu
if [ "$1" = -S ]; then
    mkdir -p "$4"
    cp "$2/version" "$4/version"
else
    printf '#!/bin/sh\necho xibe %s\n' "$(cat "$2/version")" >"$2/xibe"
    chmod +x "$2/xibe"
fi
BUILD
chmod +x "$root/tools/cmake"
export PATH="$root/tools:$PATH"
install_source() {
    sh "$installer" --prefix "$root/output" --build "$@"
}
install_source --version v1.0.0
test "$("$root/output/bin/xibe" --version)" = 'xibe 1.0.0'
if install_source --version v9.0.0; then
    echo "missing tag was silently replaced with the branch tip" >&2
    exit 1
fi
test "$("$root/output/bin/xibe" --version)" = 'xibe 1.0.0'
install_source
test "$("$root/output/bin/xibe" --version)" = 'xibe 2.0.0'
