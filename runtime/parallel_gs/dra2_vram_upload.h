#pragma once
// Upload para a cópia da VRAM do módulo de texturas HD, igual ao vram_upload do
// paraLLEl-GS, mas sem recalcular o endereço de cada pixel: fora os formatos Z
// (que fazem XOR depois da base), o endereço é página * tamanho + base * bloco +
// a posição do pixel dentro da página, e esta vem de uma tabela. O upload pixel
// a pixel era 11% da thread do jogo na arena das caldeiras.
#include "gs_util.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
#if defined(__aarch64__)
#include <arm_neon.h>
#endif

namespace dra2
{
// Posição de cada pixel dentro de uma página de 8 KB, nas unidades do formato
// (palavras, meias palavras, bytes ou nibbles), calculada por swizzle_PS2.
struct PageOffsets
{
    ParallelGS::LocalDataStructure layout;
    std::vector<uint16_t> at;

    explicit PageOffsets(uint32_t psm)
        : layout(ParallelGS::get_data_structure(psm)), at(size_t(layout.page_width) * layout.page_height)
    {
        for (uint32_t y = 0; y < layout.page_height; y++)
            for (uint32_t x = 0; x < layout.page_width; x++)
                at[size_t(y) * layout.page_width + x] = uint16_t(ParallelGS::swizzle_PS2(x, y, 0, 0, psm, ~0u));
    }
};

#if defined(__aarch64__)
// PSMT8 alinhado em blocos de 16x16: cada coluna de 64 bytes do bloco vem de 4
// linhas de 16 pixels da origem, sempre na mesma permutação (uma para colunas
// pares, outra para ímpares), então 16 bytes saem de cada instrução TBL.
struct ColumnShuffle
{
    uint8x16_t index[2][4];

    explicit ColumnShuffle(const PageOffsets &page)
    {
        for (unsigned column = 0; column < 2; column++)
        {
            uint8_t from[64];
            for (unsigned y = 0; y < 4; y++)
                for (unsigned x = 0; x < 16; x++)
                    from[page.at[size_t(column * 4 + y) * page.layout.page_width + x] - column * 64] = uint8_t(y * 16 + x);
            for (unsigned k = 0; k < 4; k++)
                index[column][k] = vld1q_u8(from + k * 16);
        }
    }
};
#endif

// Só para PSMCT32/24/16/16S e PSMT8/4/8H/4HL/4HH. vramMask é o tamanho da VRAM
// menos 1, em bytes.
template <uint32_t PSM>
void uploadPaged(uint8_t *vram, const void *data, uint32_t bp, uint32_t bw, uint32_t dstX, uint32_t dstY,
                 uint32_t width, uint32_t height, uint32_t vramMask)
{
    using namespace ParallelGS;
    static const PageOffsets page(PSM);
    constexpr bool half = PSM == PSMCT16 || PSM == PSMCT16S;
    constexpr uint32_t pageUnits = PSM == PSMT4 ? 16384 : PSM == PSMT8 ? 8192 : half ? 4096 : 2048;
    constexpr uint32_t blockUnits = pageUnits / 32;
    const uint32_t mask = PSM == PSMT4 ? (vramMask << 1) | 1 : PSM == PSMT8 ? vramMask : half ? vramMask >> 1 : vramMask >> 2;
    const uint32_t stride = PSM == PSMT8 || PSM == PSMT4 ? bw >> 1 : bw;
    const uint8_t *in = static_cast<const uint8_t *>(data);
#if defined(__aarch64__)
    if constexpr (PSM == PSMT8)
    {
        if (((dstX | dstY | width | height) & 15) == 0 && dstX + width <= 2048 && dstY + height <= 2048)
        {
            static const ColumnShuffle shuffle(page);
            for (uint32_t by = 0; by < height; by += 16)
            {
                const uint32_t ty = dstY + by;
                const uint32_t rowBase = bp * blockUnits + (ty >> page.layout.page_height_log2) * stride * pageUnits;
                const uint16_t *row = page.at.data() + size_t(ty & (page.layout.page_height - 1)) * page.layout.page_width;
                for (uint32_t bx = 0; bx < width; bx += 16)
                {
                    const uint32_t tx = dstX + bx;
                    uint8_t *block = vram + ((rowBase + (tx >> page.layout.page_width_log2) * pageUnits +
                                              row[tx & (page.layout.page_width - 1)]) & mask);
                    const uint8_t *source = in + size_t(by) * width + bx;
                    for (unsigned column = 0; column < 4; column++, source += size_t(width) * 4)
                    {
                        const uint8x16x4_t rows = {{vld1q_u8(source), vld1q_u8(source + width),
                                                    vld1q_u8(source + size_t(width) * 2),
                                                    vld1q_u8(source + size_t(width) * 3)}};
                        for (unsigned k = 0; k < 4; k++)
                            vst1q_u8(block + column * 64 + k * 16, vqtbl4q_u8(rows, shuffle.index[column & 1][k]));
                    }
                }
            }
            return;
        }
    }
#endif
    for (uint32_t y = 0; y < height; y++)
    {
        const uint32_t ty = (y + dstY) & 2047;
        const uint32_t rowBase = bp * blockUnits + (ty >> page.layout.page_height_log2) * stride * pageUnits;
        const uint16_t *row = page.at.data() + size_t(ty & (page.layout.page_height - 1)) * page.layout.page_width;
        size_t i = size_t(y) * width;
        for (uint32_t x = 0; x < width; x++, i++)
        {
            const uint32_t tx = (x + dstX) & 2047;
            const size_t at = (rowBase + (tx >> page.layout.page_width_log2) * pageUnits +
                               row[tx & (page.layout.page_width - 1)]) & mask;
            if constexpr (PSM == PSMCT32)
                std::memcpy(vram + at * 4, in + i * 4, 4);
            else if constexpr (PSM == PSMCT24)
                std::memcpy(vram + at * 4, in + i * 3, 3);
            else if constexpr (half)
                std::memcpy(vram + at * 2, in + i * 2, 2);
            else if constexpr (PSM == PSMT8)
                vram[at] = in[i];
            else if constexpr (PSM == PSMT8H)
                vram[at * 4 + 3] = in[i];
            else
            {
                const unsigned value = (in[i >> 1] >> ((i & 1) * 4)) & 15;
                if constexpr (PSM == PSMT4)
                {
                    const unsigned shift = (at & 1) * 4;
                    vram[at >> 1] = uint8_t((vram[at >> 1] & ~(15u << shift)) | (value << shift));
                }
                else // PSMT4HL e PSMT4HH: um nibble do byte mais alto da palavra
                {
                    constexpr unsigned shift = PSM == PSMT4HL ? 0 : 4;
                    uint8_t &top = vram[at * 4 + 3];
                    top = uint8_t((top & ~(15u << shift)) | (value << shift));
                }
            }
        }
    }
}
} // namespace dra2
