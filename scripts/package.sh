#!/usr/bin/env bash
# Build the Git export in isolation from untracked files in the developer tree.
set -euo pipefail
export LC_ALL=C.UTF-8
cd "$(git rev-parse --show-toplevel)"
if [[ -n "$(git status --porcelain)" ]]; then
    echo "Commit or set aside local changes before exporting a release." >&2
    exit 1
fi
source /etc/os-release
if [[ "$ID" != fedora || "$VERSION_ID" != 44 || "$(uname -m)" != x86_64 ]]; then
    echo "The current binary release target is Fedora 44 x86-64." >&2
    exit 1
fi
version="$(python3 scripts/candidate.py version)"
name="personal-pointer-$version"
binary="$name-fedora44-x86_64"
out="$PWD/dist/$version"
mkdir -p "$PWD/dist"
mkdir "$out"
work="$out/qa"
mkdir "$work"
git archive --format=tar --prefix="$name/" HEAD | gzip -n -9 > "$out/$name-source.tar.gz"
tar -xzf "$out/$name-source.tar.gz" -C "$work"
src="$work/$name"
build="$src/build/desktop"
staged="$out/$binary"
args=()
if [[ -n "${PP_SDK:-}" ]]; then args+=("-DPP_SDK=$(realpath "$PP_SDK")"); fi
cmake -S "$src" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release "${args[@]}"
cmake --build "$build" --parallel "${BUILD_JOBS:-4}"
ctest --test-dir "$build" --output-on-failure
desktop-file-validate "$src/packaging/local.nima.PersonalPointer.desktop"
cmake --install "$build" --prefix "$staged" --strip
cp "$src/packaging/user_install.py" "$staged/install.py"
cp "$src"/{LICENSE,README.md,SECURITY.md,CONTRIBUTING.md,THIRD_PARTY_NOTICES.md,CHANGELOG.md} "$staged"
cp -R "$src"/{docs,protocols} "$staged"
mkdir -p "$staged/packaging/icons"
cp "$src/packaging/icons/128.png" "$staged/packaging/icons/"
cp "$src/packaging/niri.kdl" "$staged/packaging/"
readelf -hW "$staged/bin/personal-pointer" | grep -E 'Type:.*DYN'
readelf -dW "$staged/bin/personal-pointer" | grep BIND_NOW
readelf -lW "$staged/bin/personal-pointer" | grep GNU_RELRO
readelf -lW "$staged/bin/personal-pointer" | grep -E 'GNU_STACK.* RW '
python3 "$src/tests/test_keymap.py"
python3 "$src/tests/test_install.py" "$staged"
epoch="$(git log -1 --format=%ct)"
tar -C "$out" --sort=name --owner=0 --group=0 --numeric-owner --mtime="@$epoch" -cf - "$binary" | gzip -n -9 > "$out/$binary.tar.gz"
(cd "$out" && sha256sum "$name-source.tar.gz" "$binary.tar.gz" > SHA256SUMS && sha256sum -c SHA256SUMS)
echo "Archives ready in $out. Run the virtual desktop tests in $src."
