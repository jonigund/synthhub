#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [[ -f "$HOME/.local/share/cartucho-toolchain/env.sh" ]]; then
    # shellcheck disable=SC1091
    source "$HOME/.local/share/cartucho-toolchain/env.sh"
fi
if [[ -f "$repo_root/env.sh" ]]; then
    # shellcheck disable=SC1091
    source "$repo_root/env.sh"
fi

build_dir="${BUILD_DIR:-build}"
cmake -S "$repo_root" -B "$repo_root/$build_dir" -G Ninja -DCARTUCHO_PACKAGED_BUILD=OFF
cmake --build "$repo_root/$build_dir" --parallel "${CHECK_JOBS:-6}"
ctest --test-dir "$repo_root/$build_dir" --output-on-failure
python3 "$repo_root/scripts/check_utf8_literals.py"
python3 "$repo_root/scripts/check_ui_contrast.py"
python3 "$repo_root/scripts/gera_creditos.py" --conferir
python3 "$repo_root/scripts/gera_textos_licencas.py" --conferir
# A conferência das fontes do Android só roda sob pedido (CARTUCHO_CHECK_ANDROID=1).
if [[ "${CARTUCHO_CHECK_ANDROID:-0}" == "1" ]]; then
    python3 "$repo_root/scripts/check_android_sources.py"
fi
clang-format --dry-run --Werror $(find "$repo_root/src" "$repo_root/tests" -type f \( -name '*.h' -o -name '*.hpp' -o -name '*.cpp' -o -name '*.cc' \) -print)
