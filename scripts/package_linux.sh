#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"
if [[ -f "$HOME/.local/share/cartucho-toolchain/env.sh" ]]; then
    # shellcheck disable=SC1091
    source "$HOME/.local/share/cartucho-toolchain/env.sh"
fi

version="$(sed -n 's/^project(Cartucho VERSION \([^ ]*\).*/\1/p' CMakeLists.txt | head -n1)"
[[ -n "$version" ]]
production="${PRODUCAO:-0}"
while (($#)); do
    case "$1" in
    --producao) production=1 ;;
    *) echo "Opção desconhecida: $1" >&2; exit 2 ;;
    esac
    shift
done
include_noncommercial=ON
if [[ "$production" == 1 ]]; then include_noncommercial=OFF; fi
build_dir="${BUILD_DIR:-build-pkg}"
build_path="$repo_root/$build_dir"
dist="${DIST_DIR:-$repo_root/dist}"
mkdir -p "$dist"
cmake -S "$repo_root" -B "$build_path" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCARTUCHO_PACKAGED_BUILD=ON -DSYNTHHUB_INCLUDE_NONCOMMERCIAL="$include_noncommercial" \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DSYNTHHUB_PACK_KEY_ID="${PACK_KEY_ID:-}" -DSYNTHHUB_PACK_PUBLIC_KEY="${PACK_PUBLIC_KEY:-}" \
    -DSYNTHHUB_BASE_ONLY="${BASE_ONLY:-ON}"
targets=()
# Na base enxuta os testes não ligam (comparam com os firmwares embutidos): compila só o app.
if [[ "${BASE_ONLY:-ON}" == ON ]]; then targets=(--target SynthHub); fi
cmake --build "$build_path" --parallel "${BUILD_JOBS:-6}" "${targets[@]}"

binary="$build_path/src/app/SynthHub_artefacts/Release/Synth Hub"
if [[ ! -x "$binary" ]]; then
    binary="$(find "$build_path" -type f -name 'Synth Hub' -perm -u+x -print -quit)"
fi
[[ -n "$binary" && -x "$binary" ]]
strip --strip-unneeded "$binary"
install_root="$build_path/package-root"
rm -rf "$install_root"
DESTDIR="$install_root" cmake --install "$build_path"
installed_bin="$install_root/usr/bin/Synth Hub"
[[ -x "$installed_bin" ]]

# Find direct ELF dependencies from the installed executable and include JUCE's
# runtime-loaded audio/X11 backends, which are absent from DT_NEEDED.
mkdir -p "$build_path/debian"
cat > "$build_path/debian/control" <<EOF
Source: synth-hub
Section: sound
Priority: optional
Maintainer: Synth Hub contributors
Standards-Version: 4.6.2

Package: synth-hub
Architecture: amd64
Description: Synth Hub standalone synthesizer host
EOF
deps="$(cd "$build_path" && dpkg-shlibdeps -O -e"$installed_bin" | sed -n 's/^shlibs:Depends=//p')"
runtime_pkgs="libx11-6, libxext6, libxi6, libxinerama1, libxrandr2, libxcursor1"
deps="$(printf '%s, %s' "$deps" "$runtime_pkgs" | sed 's/^, //; s/, $//')"
debian_root="$build_path/deb-root"
rm -rf "$debian_root"
mkdir -p "$debian_root/DEBIAN"
mkdir -p "$debian_root/usr/bin" "$debian_root/usr/share/doc" "$debian_root/usr/share"
cp -a "$install_root/usr/bin/Synth Hub" "$debian_root/usr/bin/"
cp -a "$install_root/usr/bin/assets" "$debian_root/usr/bin/"
cp -a "$install_root/usr/share/doc/synth-hub" "$debian_root/usr/share/doc/"
cp -a "$install_root/usr/share/applications" "$debian_root/usr/share/"
cp -a "$install_root/usr/share/icons" "$debian_root/usr/share/"
cp -a "$install_root/usr/share/metainfo" "$debian_root/usr/share/"
# Permissões padrão de pacote (a máquina de build pode usar uma máscara que libera escrita ao grupo).
chmod -R u+rwX,go+rX,go-w "$debian_root"
installed_size="$(du -sk --exclude=DEBIAN "$debian_root" | cut -f1)"
cat > "$debian_root/DEBIAN/control" <<EOF
Package: synth-hub
Version: $version
Section: sound
Priority: optional
Architecture: amd64
Maintainer: Synth Hub contributors <noreply@synthhub.invalid>
Installed-Size: $installed_size
Depends: $deps
Description: Synth Hub - sintetizadores e firmwares do SMK-37
 Toca firmwares da comunidade para o SMK-37 como instrumentos, junto com
 pads, bateria e SoundFonts. Versao de teste.
EOF
dpkg-deb --root-owner-group --build "$debian_root" "$dist/synth-hub_${version}_amd64.deb"
chmod 644 "$dist/synth-hub_${version}_amd64.deb"

appdir="$build_path/AppDir"
rm -rf "$appdir"
mkdir -p "$appdir"
mkdir -p "$appdir/usr/bin" "$appdir/usr/share/doc" "$appdir/usr/share"
cp -a "$install_root/usr/bin/Synth Hub" "$appdir/usr/bin/"
cp -a "$install_root/usr/bin/assets" "$appdir/usr/bin/"
cp -a "$install_root/usr/share/doc/synth-hub" "$appdir/usr/share/doc/"
cp -a "$install_root/usr/share/applications" "$appdir/usr/share/"
cp -a "$install_root/usr/share/icons" "$appdir/usr/share/"
cp -a "$install_root/usr/share/metainfo" "$appdir/usr/share/"
cp "$repo_root/assets/brand/png/icon-256.png" "$appdir/synth-hub.png"
cp "$repo_root/packaging/linux/synth-hub.desktop" "$appdir/synth-hub.desktop"
cat > "$appdir/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
exec "$HERE/usr/bin/Synth Hub" "$@"
EOF
chmod +x "$appdir/AppRun"
tool="$build_path/appimagetool-x86_64.AppImage"
tool_url="https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage"
tool_sha256="ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0"
if [[ ! -f "$tool" ]] || ! echo "$tool_sha256  $tool" | sha256sum --check --status; then
    curl --fail --location --retry 3 "$tool_url" --output "$tool"
fi
echo "$tool_sha256  $tool" | sha256sum --check
chmod +x "$tool"
# Gera ao lado e troca no fim: o AppImage anterior pode estar aberto, e o app em uso continua com o arquivo antigo.
image="$build_path/SynthHub-${version}-x86_64.AppImage"
ARCH=x86_64 "$tool" "$appdir" "$image"
mv -f "$image" "$dist/SynthHub-${version}-x86_64.AppImage"
printf 'Created:\n  %s\n  %s\n' "$dist/synth-hub_${version}_amd64.deb" "$dist/SynthHub-${version}-x86_64.AppImage"
