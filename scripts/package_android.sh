#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
project="$root/android/Builds/Android"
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
if [[ -f "$HOME/.local/share/cartucho-toolchain/env.sh" ]]; then
    # shellcheck disable=SC1091
    source "$HOME/.local/share/cartucho-toolchain/env.sh"
fi
: "${ANDROID_HOME:=${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}}"
export ANDROID_HOME
version="$(sed -n 's/^[[:space:]]*versionName "\([^"]*\)".*/\1/p' "$project/app/build.gradle" | head -n 1)"
[[ -n "$version" ]] || { echo "versionName ausente em build.gradle" >&2; exit 2; }
# O JUCE fica na 8.0.9 oficial; o ajuste do Oboe (taxa/burst nativos) é um patch aplicado aqui, uma vez só.
patch="$root/android/patches/juce-8.0.9-oboe-stream-info.patch"
if git -C "$root/third_party/JUCE" apply --check "$patch" 2>/dev/null; then
    git -C "$root/third_party/JUCE" apply "$patch"
    # Ao terminar (com ou sem erro) o JUCE volta a ficar idêntico ao oficial.
    trap 'git -C "$root/third_party/JUCE" apply --reverse "$patch" 2>/dev/null || true' EXIT
    echo "Patch do Oboe aplicado ao JUCE (será desfeito ao terminar)."
elif ! git -C "$root/third_party/JUCE" apply --check --reverse "$patch" 2>/dev/null; then
    echo "O patch do Oboe não se aplica ao JUCE desta pasta." >&2
    exit 2
fi
# Os assets do APK são uma cópia de assets/: sincroniza para o pacote nunca levar arquivos antigos.
assets="$project/app/src/main/assets"
rm -rf "$assets"
mkdir -p "$assets"
cp -R "$root/assets/." "$assets/"
# Código nativo otimizado (-O3): sem otimização o áudio falha no aparelho. A assinatura continua sendo a chave
# de depuração local, então o APK serve para teste, não para loja.
(
    cd "$project"
    ./gradlew :app:assembleRelease_Release --no-daemon -PSYNTHHUB_INCLUDE_NONCOMMERCIAL="$include_noncommercial"
)
apk="$project/app/build/outputs/apk/release_/release/app-release_-release.apk"
[[ -f "$apk" ]] || { echo "APK não encontrado: $apk" >&2; exit 3; }
dist="${DIST_DIR:-$root/dist}"
mkdir -p "$dist"
output="$dist/SynthHub-$version.apk"
cp "$apk" "$output"
zipalign="$ANDROID_HOME/build-tools/$(ls "$ANDROID_HOME/build-tools" | sort -V | tail -n 1)/zipalign"
apksigner="${zipalign%/zipalign}/apksigner"
"$zipalign" -c -P 16 4 "$output"
"$apksigner" verify "$output"
echo "$output"
