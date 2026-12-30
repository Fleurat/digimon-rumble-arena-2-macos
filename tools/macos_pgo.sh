#!/bin/bash
# Build do jogo com otimização guiada por perfil (PGO), no macOS (Apple clang).
#
#   tools/macos_pgo.sh
#
# 1) compila o jogo instrumentado; 2) joga três partidas sozinho, sem janela e
# mudo, com uma cópia do save (o save verdadeiro não é tocado); 3) junta os
# contadores em .cache/pgo/dra2.profdata; 4) recompila usando o perfil. Leva
# cerca de meia hora num M1 Max e deixa build/dra2 otimizado. O disco vem da
# linha "disc = ..." de ../settings.txt, e o build/ precisa já estar configurado
# (docs/macos.md). Para voltar ao build sem perfil:
#   cmake -S . -B build -DDRA2_PGO=
# O perfil é derivado do código do jogo: fica em .cache/, fora do git.
set -eu
REPO="$(cd "$(dirname "$0")/.." && pwd)"
ROOT="$(dirname "$REPO")"
WORK="$REPO/.cache/pgo"
JOBS="$(sysctl -n hw.ncpu)"
TEXTURES="$ROOT/textures/SLUS-21067/replacements"

DISC="$(sed -n 's/^[[:space:]]*disc[[:space:]]*=[[:space:]]*\(.*[^[:space:]]\)[[:space:]]*$/\1/p' "$ROOT/settings.txt" | tail -n 1)"
DISC="${DISC/#\~/$HOME}"
[ -f "$DISC" ] || { echo "Imagem do disco não encontrada (linha 'disc' de $ROOT/settings.txt)."; exit 1; }
[ -f "$REPO/build/CMakeCache.txt" ] || { echo "Configure o build antes (docs/macos.md)."; exit 1; }
[ -d "$TEXTURES" ] || TEXTURES=""

cmake -S "$REPO" -B "$REPO/build" -DDRA2_PGO=generate
cmake --build "$REPO/build" --target dra2 -j"$JOBS"

rm -rf "$WORK/raw" "$WORK/run"
mkdir -p "$WORK/raw" "$WORK/run"

# Roteiros do controle (tempo em segundos, botões do PS2 ativos em 0): quatro
# lutadores em duas arenas e uma luta sozinho, atacando sem parar.
python3 - "$WORK/run" <<'EOF'
import sys
bits = dict(START=3, RIGHT=5, DOWN=6, LEFT=7, TRI=12, CIRCLE=13, CROSS=14, SQUARE=15)
boot = [(1.8, "START"), (2.5, "CROSS"), (2.65, "DOWN"), (2.8, "CROSS"), (9.4, "START"), (15.7, "START")]
versus = [(t, "CROSS") for t in range(24, 59, 3)] + [(62, "START")]
single = [(24, "LEFT")] + [(t, "CROSS") for t in range(30, 51, 4)] + [(54, "START"), (58, "CROSS"),
          (66, "CROSS"), (70, "CROSS")]
combo = ["SQUARE", "SQUARE", "TRI", "CROSS", "SQUARE", "CIRCLE", "SQUARE", "SQUARE"]

def fight(start, end):
    events, t, step = [], float(start), 0
    while t < end:
        side = "LEFT" if step % 2 else "RIGHT"
        events.append((t, side, 0.4))
        for i, key in enumerate(combo):
            events.append((t + 0.5 + 0.4 * i, key, 0.1))
        t += 4.0
        step += 1
    return events

def arena(presses):
    return versus + [(66 + 2.5 * i, "RIGHT") for i in range(presses)] + [(80, "CROSS")]

scripts = {
    "lava": boot + arena(3),
    "steamworks": boot + arena(5),
    "single": boot + single,
}
for name, presses in scripts.items():
    events = [(t, k, 0.15) for t, k in presses] + fight(95, 180)
    lines = ["0.000000 65535 128 128 128 128"]
    for t, key, hold in sorted(events):
        lines.append(f"{t:.3f} {0xFFFF & ~(1 << bits[key])} 128 128 128 128")
        lines.append(f"{t + hold:.3f} 65535 128 128 128 128")
    open(f"{sys.argv[1]}/{name}.pad", "w").write("\n".join(lines) + "\n")
EOF

for name in lava steamworks single; do
    save="$WORK/run/$name"
    mkdir -p "$save/shots" "$save/vu"
    [ ! -d "$REPO/game/mc0" ] || cp -R "$REPO/game/mc0" "$save/mc0"
    echo "Treino: $name (3 minutos; imagens a cada 5 s em $save/shots)"
    cd "$REPO/game"
    env DRA2_HEADLESS=1 DRA2_VOLUME=0 DRA2_VIBRATION=off DRA2_ISO="$DISC" \
        DRA2_GS_BACKEND=gpu-present DRA2_ASPECT=16:9 DRA2_RESOLUTION=2x DRA2_HUD=keep \
        DRA2_FILTER=sharp DRA2_TEXTURES=full DRA2_HD_TEXTURES="$TEXTURES" \
        DRA2_SCREENSHOT_DIR="$save/shots" \
        DRA2_SAVE_DIR="$save" DRA2_VU_DUMP_DIR="$save/vu" DRA2_PAD_REPLAY="$WORK/run/$name.pad" \
        GRANITE_VULKAN_LIBRARY=/opt/homebrew/lib/libvulkan.1.dylib \
        LLVM_PROFILE_FILE="$WORK/raw/$name-%p.profraw" \
        "$REPO/build/dra2" "$REPO/game/SLUS_210.67" >"$save.log" 2>&1 &
    game=$!
    sleep 180
    kill -TERM "$game" 2>/dev/null || {
        echo "O jogo parou sozinho; veja $save.log. build/ ficou no modo de treino:"
        echo "cmake -S . -B build -DDRA2_PGO= volta ao normal."
        exit 1
    }
    wait "$game" || true
    cd "$REPO"
done

xcrun llvm-profdata merge -o "$WORK/dra2.profdata" "$WORK"/raw/*.profraw
cmake -S "$REPO" -B "$REPO/build" -DDRA2_PGO=use
cmake --build "$REPO/build" --target dra2 -j"$JOBS"
echo "Pronto: $REPO/build/dra2 usa o perfil. tools/make_macos_app.sh refaz o app."
