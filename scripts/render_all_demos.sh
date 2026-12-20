#!/usr/bin/env bash
set -euo pipefail

# Gera demos de áudio para firmwares registrados e um resumo em Markdown.
# Uso: scripts/render_all_demos.sh [diretorio_build_com_render_demo]

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

BUILD_DIR_HINT="${1:-}"
RENDER_DEMO=""
if [[ -n "$BUILD_DIR_HINT" && -x "$BUILD_DIR_HINT/tools/render_demo" ]]; then
  RENDER_DEMO="$BUILD_DIR_HINT/tools/render_demo"
elif [[ -x "$ROOT_DIR/build-tools/tools/render_demo" ]]; then
  RENDER_DEMO="$ROOT_DIR/build-tools/tools/render_demo"
elif [[ -x "$ROOT_DIR/build/tools/render_demo" ]]; then
  RENDER_DEMO="$ROOT_DIR/build/tools/render_demo"
else
  echo "Erro: não encontrei o executável render_demo. Construa primeiro (ex.: em build-tools)." >&2
  exit 1
fi

OUT_DIR="$ROOT_DIR/build-demo"
mkdir -p "$OUT_DIR"

# Lista de IDs conhecidos (padrão sem smktron). Tente gerar para cada um.
IDS=("erik37" "fmini1" "skiff" "smksynth" "snoop37" "x0x" "zen1" "atelier" "obervave" "s1vave" "fomni" "jr106")

SUMMARY="$OUT_DIR/resumo.md"
echo "# Resumo das demonstrações de áudio (render_demo)" > "$SUMMARY"
echo "" >> "$SUMMARY"
echo "Gerado automaticamente. Arquivos WAV em \`build-demo/\`." >> "$SUMMARY"
echo "" >> "$SUMMARY"
echo "| Firmware (id) | Arquivo WAV | Pico dBFS | RMS dBFS | DC | Centroide (Hz) | T60 (s) | Energia >20 kHz (%) |" >> "$SUMMARY"
echo "|---|---|---:|---:|---:|---:|---:|---:|" >> "$SUMMARY"

for id in "${IDS[@]}"; do
  wav="$OUT_DIR/${id}.wav"
  echo "==> Gerando demo para: $id"
  if ! "$RENDER_DEMO" "$id" "$wav" >/dev/null 2>&1; then
    echo "| $id | falha ao gerar | - | - | - | - | - | - |" >> "$SUMMARY"
    echo "Aviso: falha ao gerar $id" >&2
    continue
  fi
  # analisar
  analysis=$(python3 "$SCRIPT_DIR/analyze_wav.py" "$wav" 2>&1 || true)
  pico=$(echo "$analysis" | grep "Pico (dBFS)" | awk -F' ' '{print $(NF)}')
  rms=$(echo "$analysis" | grep "RMS (dBFS)" | awk -F' ' '{print $(NF)}')
  dc=$(echo "$analysis" | grep "DC (média)" | awk -F' ' '{print $(NF)}')
  cent=$(echo "$analysis" | grep "Centroide espectral" | awk -F' ' '{print $(NF)}')
  t60=$(echo "$analysis" | grep "Tempo de decaimento" | awk -F' ' '{print $(NF-1)}')
  e20=$(echo "$analysis" | grep "Energia acima de 20 kHz" | awk -F' ' '{print $(NF)}')
  echo "| $id | ${id}.wav | ${pico:--} | ${rms:--} | ${dc:--} | ${cent:--} | ${t60:--} | ${e20:--} |" >> "$SUMMARY"
done

echo "" >> "$SUMMARY"
echo "Observação: valores aproximados extraídos automaticamente pelo script \`scripts/analyze_wav.py\`." >> "$SUMMARY"
echo "Concluído. Resumo em: $SUMMARY"
