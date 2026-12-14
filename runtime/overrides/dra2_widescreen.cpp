// Widescreen e ultrawide para Digimon Rumble Arena 2 (SLUS_210.67).
//
// A imagem de 640x448 do jogo é esticada pela janela até a proporção escolhida
// (DRA2_ASPECT, ver runtime/ps2_host_display.h). Para nada ficar achatado:
//  - câmera 3D: o campo de visão cresce para os lados (Hor+);
//  - 2D (HUD, textos, menus): cada peça é encolhida em torno do centro; peças
//    que cobrem a tela toda (fades, fundos) continuam cobrindo.
// Os patches da comunidade para este jogo mexem nas mesmas duas câmeras:
// https://github.com/PCSX2/pcsx2_patches/blob/main/patches/SLUS-21067_568A5C78.pnach
//
// DRA2_HUD=stretched deixa o 2D esticado até as bordas, sem a correção.
// DRA2_TRACE_2D=1 registra os retângulos 2D desenhados (diagnóstico).

#include "game_overrides.h"
#include "ps2_runtime.h"
#include "runtime/ps2_host_display.h"
#include "runtime/ps2_memory.h"
#include "ps2_recompiled_functions.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <string_view>

namespace
{
    // 0x003A8990: monta a matriz de projeção e os seis planos de recorte da
    // câmera 3D. f12 = esquerda, f13 = direita, f14 = baixo, f15 = cima,
    // f16 = near, f17 = far. Multiplicar esquerda e direita abre a imagem para
    // os lados, e o recorte acompanha, então nada some nas bordas.
    void frustumWidescreen(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const float factor = ps2display::widescreenFactor();
        ctx->f[12] *= factor;
        ctx->f[13] *= factor;
        FUN_003a8990_0x3a8990(rdram, ctx, runtime);
    }

    // Lote 2D do jogo: vértices de 0x2C bytes (x, y, z no começo) e índices de
    // 16 bits. A origem fica no centro da tela, que vai de -320 a 320 em x
    // (medido com DRA2_TRACE_2D).
    constexpr uint32_t kIm2dVertices = 0x00544040u;
    constexpr uint32_t kIm2dStride = 0x2Cu;
    constexpr uint32_t kIm2dMaxVertices = (0x005462A0u - kIm2dVertices) / kIm2dStride;
    constexpr uint32_t kIm2dMaxIndices = (0x005464F8u - 0x005462A0u) / 2u;

    struct Box
    {
        float left = 1e9f, right = -1e9f, top = 1e9f, bottom = -1e9f;
    };

    void adjust2d(uint8_t *rdram, uint32_t indexAddress, uint32_t indexCount,
                  uint32_t vertexCount, uint32_t corners, float factor)
    {
        static const bool trace = std::getenv("DRA2_TRACE_2D") != nullptr;
        const uint8_t *indices = getConstMemPtr(rdram, indexAddress);
        uint8_t *vertices = getMemPtr(rdram, kIm2dVertices);
        if (!indices || !vertices)
            return;

        // Cada peça (quad, triângulo ou linha) é o grupo de vértices ligados
        // pelos índices.
        std::array<uint16_t, kIm2dMaxVertices> parent{};
        for (uint32_t v = 0; v < vertexCount; ++v)
            parent[v] = static_cast<uint16_t>(v);
        const auto find = [&parent](uint32_t v) {
            while (parent[v] != v)
                v = parent[v] = parent[parent[v]];
            return v;
        };
        for (uint32_t i = 0; i + corners <= indexCount; i += corners)
        {
            uint16_t first = 0;
            std::memcpy(&first, indices + i * 2u, 2);
            for (uint32_t c = 1; c < corners; ++c)
            {
                uint16_t other = 0;
                std::memcpy(&other, indices + (i + c) * 2u, 2);
                if (first >= vertexCount || other >= vertexCount)
                    return;
                parent[find(other)] = static_cast<uint16_t>(find(first));
            }
        }

        std::array<Box, kIm2dMaxVertices> boxes;
        for (uint32_t v = 0; v < vertexCount; ++v)
        {
            float xy[2];
            std::memcpy(xy, vertices + v * kIm2dStride, sizeof(xy));
            Box &box = boxes[find(v)];
            box.left = std::min(box.left, xy[0]);
            box.right = std::max(box.right, xy[0]);
            box.top = std::min(box.top, xy[1]);
            box.bottom = std::max(box.bottom, xy[1]);
        }

        if (trace)
        {
            static std::set<std::string> seen;
            for (uint32_t v = 0; v < vertexCount && seen.size() < 2000u; ++v)
            {
                if (find(v) != v)
                    continue;
                char line[96];
                std::snprintf(line, sizeof(line), "x %.0f..%.0f y %.0f..%.0f",
                              boxes[v].left, boxes[v].right, boxes[v].top, boxes[v].bottom);
                if (seen.insert(line).second)
                    std::fprintf(stderr, "[dra2:2d] %s\n", line);
            }
        }

        if (factor <= 1.001f)
            return;
        for (uint32_t v = 0; v < vertexCount; ++v)
        {
            const Box &box = boxes[find(v)];
            if (box.left <= -318.0f && box.right >= 318.0f)
                continue;
            float x = 0.0f;
            std::memcpy(&x, vertices + v * kIm2dStride, sizeof(x));
            x /= factor;
            std::memcpy(vertices + v * kIm2dStride, &x, sizeof(x));
        }
    }

    // 0x00428E80: envia um lote ao GS. a0 = número de índices, a1 = índices,
    // a2 = número de vértices, a3 = vértices, t1 = primitiva (2 = linhas).
    // Só o lote 2D é ajustado; outros efeitos usam vértices próprios.
    void flush2dWidescreen(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        static const bool stretched = [] {
            const char *value = std::getenv("DRA2_HUD");
            return value && std::string_view(value) == "stretched";
        }();
        const uint32_t indexCount = getRegU32(ctx, 4);
        const uint32_t vertexCount = getRegU32(ctx, 6);
        if (getRegU32(ctx, 7) == kIm2dVertices && vertexCount <= kIm2dMaxVertices &&
            indexCount <= kIm2dMaxIndices)
        {
            adjust2d(rdram, getRegU32(ctx, 5), indexCount, vertexCount,
                     getRegU32(ctx, 9) == 2u ? 2u : 3u,
                     stretched ? 1.0f : ps2display::widescreenFactor());
        }
        FUN_00428e80_0x428e80(rdram, ctx, runtime);
    }

    void applyWidescreen(PS2Runtime &runtime)
    {
        runtime.replaceFunction(0x003A8990u, frustumWidescreen);
        runtime.replaceFunction(0x00428E80u, flush2dWidescreen);
    }
}

PS2_REGISTER_GAME_OVERRIDE("Digimon Rumble Arena 2 widescreen", "SLUS_210.67", 0x00100008u, 0xA6702034u, applyWidescreen);
