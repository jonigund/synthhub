#!/usr/bin/env bash
# Os demais firmwares já vêm no app (FirmwareRegistry.cpp) e não podem ser instalados como pacote.
# Gera pacotes .shfw de TESTE (chave de teste, nunca de release) a partir de um build já compilado.
# Uso: scripts/package_test_packs.sh <pasta-de-build> [pasta-de-saida]
# A chave de teste fica sempre em <pasta-de-build>/pacotes-teste, nunca junto dos pacotes de outra pasta.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
build="$(cd "${1:?informe a pasta de build}" && pwd)"
keys="$build/pacotes-teste"
mkdir -p "$keys" "${2:-$keys}"
out="$(cd "${2:-$keys}" && pwd)"
shfw="$(find "$build/tools" -name shfw -type f -perm -u+x | head -1)"
[ -f "$keys/chave-teste" ] || "$shfw" keygen "$keys/chave-teste"
system=linux
[ "$(uname -s)" = Darwin ] && system=macos
pack() { # id nome versão licença pasta-do-firmware uso-comercial código-fonte
    local lib
    lib="$(find "$build/src/firmware" \( -name "libshfw_$1.so" -o -name "libshfw_$1.dylib" \) | head -1)"
    [ -n "$lib" ] || { echo "sem biblioteca para $1 (não compilado)"; return 0; }
    cp "$lib" "$out/libfw_$1.so"
    if [ "$(uname -s)" = Darwin ]; then
        strip -x "$out/libfw_$1.so"
        codesign --force --sign "${DEVELOPER_ID_APP:--}" "$out/libfw_$1.so" # o strip invalida a assinatura
    else
        strip --strip-unneeded "$out/libfw_$1.so"
    fi
    local src="$root/third_party/firmwares/$5" extra
    cp "$src/LICENSE" "$out/LICENSE-$1"
    for extra in "$src"/LICENSING.md "$src"/CREDITS.md "$src"/LICENSES/*; do
        [ -f "$extra" ] || continue
        printf '\n\n===== %s =====\n\n' "$(basename "$extra")" >> "$out/LICENSE-$1"
        cat "$extra" >> "$out/LICENSE-$1"
    done
    cat > "$out/$1.json" <<JSON
{"id":"$1","name":"$2","version":"$3","license":"$4","key_id":"teste","library":"lib/libfw_$1.so",
 "max_instances":2,"commercial_use":$6,"source_url":"$7",
 "files":[{"path":"lib/libfw_$1.so","from":"libfw_$1.so"},{"path":"LICENSE","from":"LICENSE-$1"}]}
JSON
    "$shfw" pack "$out/$1.json" "$keys/chave-teste" "$out/$1-$3-$system-$(uname -m).shfw"
    rm -f "$out/libfw_$1.so" "$out/LICENSE-$1" "$out/$1.json"
}
pack fmini1 FMini-1 2.6.0 GPL-3.0-only fmini1 true https://github.com/ruppert/fmini-1.git
pack smktron SMKTRON 0.3.0 GPL-3.0-only smktron false https://github.com/4t59m4f784-creator/SMKTRON
pack erik37 Erik37 1.3 MPL-2.0 erik37 true https://github.com/genkigenki/erik37
pack x0x X0X 0.2 GPL-3.0-only x0x true https://github.com/genkigenki/fm1-x0x
pack zen1 ZEN-1 1.0.2 GPL-3.0-only zen1 true https://github.com/genkigenki/zen-1
echo "Pacotes em $out"
