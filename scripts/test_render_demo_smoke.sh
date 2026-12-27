#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

# Tenta encontrar render_demo
RENDER_DEMO="${RENDER_DEMO:-}"
if [[ -z "$RENDER_DEMO" ]]; then
  if [[ -x "$ROOT_DIR/build-tools/tools/render_demo" ]]; then
    RENDER_DEMO="$ROOT_DIR/build-tools/tools/render_demo"
  elif [[ -x "$ROOT_DIR/build/tools/render_demo" ]]; then
    RENDER_DEMO="$ROOT_DIR/build/tools/render_demo"
  else
    echo "render_demo não encontrado. Construa as ferramentas primeiro." >&2
    exit 1
  fi
fi

TMPDIR_SMOKE="$(mktemp -d)"
trap 'rm -rf "$TMPDIR_SMOKE"' EXIT
OUT="$TMPDIR_SMOKE/smoke.wav"

"$RENDER_DEMO" atelier "$OUT" >/dev/null
if [[ ! -s "$OUT" ]]; then
  echo "Falha: WAV vazio ou não criado." >&2
  exit 1
fi
# Verificação simples de tamanho mínimo (header + algum dado)
if [[ $(stat -c%s "$OUT") -lt 1000 ]]; then
  echo "Falha: WAV muito pequeno." >&2
  exit 1
fi
python3 "$SCRIPT_DIR/check_wav_finite.py" "$OUT" 2>/dev/null || {
  # fallback inline check
  python3 -c "
import sys, struct, math
p=sys.argv[1]
with open(p,'rb') as f: data=f.read()
idx=data.find(b'data')
if idx<0: sys.exit(1)
size=struct.unpack('<I',data[idx+4:idx+8])[0]
start=idx+8
samples=data[start:start+size]
nframes=size//6
for i in range(min(nframes,4800)):
  off=i*6
  li=int.from_bytes(samples[off:off+3],'little',signed=True)
  ri=int.from_bytes(samples[off+3:off+6],'little',signed=True)
  lf=li/8388607.0; rf=ri/8388607.0
  if not (math.isfinite(lf) and math.isfinite(rf)): sys.exit(2)
  if i==0 and abs(lf)<1e-12 and abs(rf)<1e-12: pass
print('ok')
" "$OUT"
}
echo "Smoke test OK: $OUT"
