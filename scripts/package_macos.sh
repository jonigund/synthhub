#!/bin/bash
# Gera o Synth Hub para macOS (Apple Silicon) no próprio Mac: "Synth Hub.app" e um .dmg.
#
#   scripts/package_macos.sh               compila, empacota, confere a abertura e roda os testes
#   scripts/package_macos.sh --sem-testes  só compila e empacota
#
# Não usa sudo nem Homebrew. Precisa das Command Line Tools da Apple (xcode-select --install) e de internet
# na primeira vez. As ferramentas ficam em .macos-tools/ e tudo o que é gerado, em build-macos*/ e dist/.
# Assinatura local ("ad-hoc"): serve para testar neste Mac, não para distribuir.
set -euo pipefail

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo"
mkdir -p dist
log="$repo/dist/macos-build.log"
exec > >(tee "$log") 2>&1

step() { printf '\n=== %s ===\n' "$1"; }
fail() {
    printf '\nERRO: %s\nEnvie o arquivo %s para análise.\n' "$1" "$log"
    exit 1
}
trap 'printf "\nA etapa falhou (linha %s). Envie o arquivo %s para análise.\n" "$LINENO" "$log"' ERR

run_tests=1
production="${PRODUCAO:-0}"
variant_of() { if [[ "$1" == 1 ]]; then echo producao; else echo teste; fi; }
for argument in "$@"; do
    case "$argument" in
    --sem-testes) run_tests=0 ;;
    --producao) production=1 ;;
    *) fail "opção desconhecida: $argument" ;;
    esac
done

outdir="$repo/dist/$(variant_of "$production")"
mkdir -p "$outdir"
step "1/7 Conferir o Mac"
[[ "$(uname -s)" == "Darwin" ]] || fail "este script só roda no macOS."
[[ "$(uname -m)" == "arm64" ]] || fail "este script gera o app para Apple Silicon; rode num terminal nativo (sem Rosetta)."
xcode-select -p >/dev/null 2>&1 || fail "faltam as ferramentas da Apple. Rode: xcode-select --install"
sw_vers
xcrun clang --version | head -n 1
command -v python3 >/dev/null || fail "python3 não encontrado (vem com as ferramentas da Apple)."
python3 --version

step "2/7 Baixar o código de terceiros (submódulos)"
git submodule sync --quiet
git submodule update --init --recursive
git submodule status
git log --oneline -1

step "3/7 Preparar as ferramentas de build em .macos-tools/"
tools="$repo/.macos-tools"
[[ -x "$tools/bin/python" ]] || python3 -m venv "$tools"
# shellcheck disable=SC1091
source "$tools/bin/activate"
python -m pip install --quiet --upgrade pip
python -m pip install --quiet "cmake>=3.28,<4" ninja pillow numpy lz4 fonttools
cmake --version | head -n 1

configure() { # pasta, opção de pacote
    cmake -S "$repo" -B "$1" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
        -DPython3_EXECUTABLE="$tools/bin/python" -DCARTUCHO_PACKAGED_BUILD="$2" "${@:3}" \
        -DSYNTHHUB_INCLUDE_NONCOMMERCIAL="$([[ "$production" == 1 ]] && echo OFF || echo ON)"
}
jobs="$(sysctl -n hw.ncpu)"

step "4/7 Compilar o app (alguns minutos)"
# O app leva os firmwares que o acompanham (FirmwareRegistry.cpp); os demais saem como pacotes .shfw, para instalar
# pelo menu Firmwares. BASE_ONLY=OFF embute todos, como antes. A chave é de teste e fica em build-macos-testes.
lean=()
if [[ "${BASE_ONLY:-ON}" == ON ]]; then
    configure "$repo/build-macos-testes" OFF
    pack_targets=(shfw shfw_erik37 shfw_fmini1 shfw_x0x shfw_zen1)
    if [[ "$production" != 1 ]]; then pack_targets+=(shfw_smktron); fi
    cmake --build "$repo/build-macos-testes" --target "${pack_targets[@]}" --parallel "$jobs"
    scripts/package_test_packs.sh "$repo/build-macos-testes" "$outdir/firmwares"
    lean=(-DSYNTHHUB_BASE_ONLY=ON -DSYNTHHUB_PACK_KEY_ID=teste
        "-DSYNTHHUB_PACK_PUBLIC_KEY=$(cat "$repo/build-macos-testes/pacotes-teste/chave-teste.pub")")
else
    lean=(-DSYNTHHUB_BASE_ONLY=OFF)
fi
configure "$repo/build-macos" ON "${lean[@]}"
cmake --build "$repo/build-macos" --target SynthHub --parallel "$jobs"
app="$(find "$repo/build-macos/src/app" -type d -name 'Synth Hub.app' -print | head -n 1)"
[[ -n "$app" ]] || fail "\"Synth Hub.app\" não foi gerado."

step "5/7 Montar, assinar e criar o .dmg"
version="$(sed -n 's/^project(Cartucho VERSION \([^ ]*\).*/\1/p' CMakeLists.txt | head -n 1)"
stage="$repo/build-macos/dmg"
rm -rf "$stage"
mkdir -p "$stage"
ditto "$app" "$stage/Synth Hub.app"
bundle="$stage/Synth Hub.app"
resources="$bundle/Contents/Resources"
mkdir -p "$resources/assets" "$resources/licencas"
ditto "$repo/assets" "$resources/assets"
cp "$repo/LICENSE" "$repo/licencas/LICENCAS.md" "$resources/licencas/"
cp "$repo/third_party/JUCE/LICENSE.md" "$resources/licencas/JUCE-LICENSE.md"
cp "$repo/third_party/monocypher/LICENCE.md" "$resources/licencas/Monocypher-LICENCE.md"
for firmware in "$repo"/third_party/firmwares/*/; do
    name="$(basename "$firmware")"
    if [[ ( "$name" == smktron || "$name" == fmel1 ) && "$production" == 1 ]]; then continue; fi
    mkdir -p "$resources/licencas/$name"
    for document in LICENSE LICENSING.md CREDITS.md NOTICE-JR106.md; do
        if [[ -f "$firmware$document" ]]; then cp "$firmware$document" "$resources/licencas/$name/"; fi
    done
    if [[ -d "${firmware}LICENSES" ]]; then ditto "${firmware}LICENSES" "$resources/licencas/$name/LICENSES"; fi
done
strip -x "$bundle/Contents/MacOS/Synth Hub"
# Assinatura: com DEVELOPER_ID_APP="Developer ID Application: Nome (TIME)" assina de verdade (runtime reforçado);
# sem ele, assinatura local "ad-hoc" (serve para testar neste Mac e nos Macs onde o arquivo chegar sem quarentena).
if [[ -n "${DEVELOPER_ID_APP:-}" ]]; then
    codesign --force --deep --options runtime --timestamp --sign "$DEVELOPER_ID_APP" "$bundle"
else
    codesign --force --deep --sign - "$bundle"
fi
codesign --verify --deep --strict "$bundle"
lipo -info "$bundle/Contents/MacOS/Synth Hub"

# Instalador de duplo clique (.pkg): abre o Instalador do macOS, "Continuar" e "Instalar"; o app vai para Aplicações.
pkgroot="$repo/build-macos/pkgroot"
pkgscripts="$repo/build-macos/pkgscripts"
rm -rf "$pkgroot" "$pkgscripts"
mkdir -p "$pkgroot" "$pkgscripts"
ditto "$bundle" "$pkgroot/Synth Hub.app"
cat >"$pkgscripts/postinstall" <<'POSTINSTALL'
#!/bin/bash
# Depois de instalar, tira a marca de quarentena do app para ele abrir sem pedir confirmação.
app="/Applications/Synth Hub.app"
if [[ -d "$app" ]]; then xattr -dr com.apple.quarantine "$app" 2>/dev/null || true; fi
exit 0
POSTINSTALL
chmod +x "$pkgscripts/postinstall"
componentplist="$repo/build-macos/component.plist"
pkgbuild --analyze --root "$pkgroot" "$componentplist" >/dev/null
/usr/libexec/PlistBuddy -c "Set :0:BundleIsRelocatable false" "$componentplist"
componentpkg="$repo/build-macos/SynthHub-component.pkg"
pkgbuild --root "$pkgroot" --component-plist "$componentplist" --scripts "$pkgscripts" \
    --identifier br.com.synthhub.app --version "$version" --install-location /Applications "$componentpkg"
pkg="$outdir/SynthHub-$version-macos-arm64.pkg"
rm -f "$pkg"
if [[ -n "${DEVELOPER_ID_INSTALLER:-}" ]]; then
    productbuild --package "$componentpkg" --sign "$DEVELOPER_ID_INSTALLER" --timestamp "$pkg"
else
    productbuild --package "$componentpkg" "$pkg"
fi
# Notarização (opcional; só com conta de desenvolvedor Apple): NOTARY_PROFILE=<perfil do notarytool no chaveiro>.
if [[ -n "${NOTARY_PROFILE:-}" ]]; then
    xcrun notarytool submit "$pkg" --keychain-profile "$NOTARY_PROFILE" --wait
    xcrun stapler staple "$pkg"
fi
pkgutil --check-signature "$pkg" || true

ln -s /Applications "$stage/Applications"
dmg="$outdir/SynthHub-$version-macos-arm64.dmg"
rm -f "$dmg"
hdiutil create -volname "Synth Hub" -srcfolder "$stage" -ov -format UDZO "$dmg"

step "6/7 Conferir que o app abre e desenha a tela"
shot="$outdir/macos-tela-firmwares.png"
rm -f "$shot"
"$bundle/Contents/MacOS/Synth Hub" --screenshot "$shot" --screen firmwares --size 1280x900 --shell &
pid=$!
for _ in $(seq 1 60); do
    kill -0 "$pid" 2>/dev/null || break
    sleep 1
done
if kill -0 "$pid" 2>/dev/null; then
    kill "$pid" || true
    fail "o app não terminou a captura de tela em 60 s."
fi
wait "$pid" || fail "o app fechou com erro durante a captura de tela."
[[ -s "$shot" ]] || fail "a captura de tela não foi gravada."

tests_result="não executados"
if [[ "$run_tests" == 1 ]]; then
    step "7/7 Rodar os testes (compila uma segunda vez; pode demorar)"
    if configure "$repo/build-macos-testes" OFF &&
        cmake --build "$repo/build-macos-testes" --parallel "$jobs" &&
        ctest --test-dir "$repo/build-macos-testes" --output-on-failure --timeout 300; then
        tests_result="todos passaram"
    else
        tests_result="HOUVE FALHAS (o .dmg foi gerado mesmo assim; envie o log)"
    fi
fi

step "Pronto"
echo "Instalador (duplo clique): $pkg"
echo "Alternativa (arrastar):    $dmg"
if [[ "${BASE_ONLY:-ON}" == ON ]]; then echo "Firmwares extras: $outdir/firmwares"; fi
echo "Imagem da tela:  $shot"
echo "Testes:          $tests_result"
echo "Log completo:    $log"
echo "Versão:          $(variant_of "$production") (SMKTRON e FMEL-1 $([[ "$production" == 1 ]] && echo ausentes || echo incluídos))"
(cd "$outdir" && shasum -a 256 ./*.pkg ./*.dmg | tee SHA256SUMS.txt)
echo "Próximo passo:   siga scripts/validar_macos.md"
