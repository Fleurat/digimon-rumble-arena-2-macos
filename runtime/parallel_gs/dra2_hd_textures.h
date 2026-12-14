// Texturas HD de um pacote no formato do PCSX2 (replacements/*.dds, DXT5).
// O nome de cada arquivo é TEX0Hash-CLUTHash-bits, calculado como no PCSX2:
// https://github.com/PCSX2/pcsx2/blob/master/pcsx2/GS/Renderers/HW/GSTextureCache.cpp
//  - TEX0Hash: XXH3-64 dos blocos de 256 bytes da VRAM cobertos pela textura,
//    linha a linha de blocos. Textura menor que um bloco, ou nos bits altos de
//    um pixel de 32 bits: os índices, linha a linha.
//  - CLUTHash: XXH3-64 da paleta expandida em 32 bits.
//  - bits: PSM | TW<<6 | TH<<10 | TEXA<<15 (TEXA só nos formatos diretos de
//    24 e 16 bits). O bit 14 (o antigo TCC) é ignorado.
// A VRAM do paraLLEl-GS fica na GPU, então há aqui uma cópia na CPU,
// alimentada pelas mesmas transferências (patches/parallel_gs/0004).
#pragma once
#include "device.hpp"
#include "gs_interface.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class Dra2HdTextures final : public ParallelGS::TextureReplacer
{
public:
    static constexpr uint32_t kVramSize = 4 * 1024 * 1024;

    // Devolve nulo se a pasta não tiver nenhuma textura reconhecível.
    static std::unique_ptr<Dra2HdTextures> open(Vulkan::Device &device, const std::string &directory);

    // A cópia da VRAM: o que o adaptador escreve direto na VRAM vem para cá também.
    uint8_t *vram() { return m_vram.data(); }

    void upload(const ParallelGS::BITBLTBUFBits &bitbltbuf, const ParallelGS::TRXPOSBits &trxpos,
                const ParallelGS::TRXREGBits &trxreg, const void *data, size_t size) override;
    void local_copy(const ParallelGS::BITBLTBUFBits &bitbltbuf, const ParallelGS::TRXPOSBits &trxpos,
                    const ParallelGS::TRXREGBits &trxreg) override;
    void load_clut(const ParallelGS::TEX0Bits &tex0, const ParallelGS::TEXCLUTBits &texclut) override;
    Vulkan::ImageHandle replace(const ParallelGS::TEX0Bits &tex0, const ParallelGS::TEXABits &texa) override;

private:
    struct Key
    {
        uint64_t texture;
        uint64_t clut;
        uint32_t bits;
        bool operator==(const Key &o) const { return texture == o.texture && clut == o.clut && bits == o.bits; }
    };
    struct KeyHash
    {
        size_t operator()(const Key &k) const { return size_t(k.texture ^ (k.clut * 31) ^ k.bits); }
    };

    explicit Dra2HdTextures(Vulkan::Device &device);

    uint32_t readPixel(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y) const;
    void writePixel(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t value);
    unsigned readPalette(const ParallelGS::TEX0Bits &tex0, const ParallelGS::TEXABits &texa,
                         uint32_t (&colors)[256]) const;
    uint64_t hashTexture(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t width, uint32_t height) const;
    uint32_t highestAlpha(const ParallelGS::TEX0Bits &tex0, uint32_t width, uint32_t height,
                          const uint32_t *palette) const;
    Vulkan::ImageHandle load(const std::string &path, uint32_t originalAlpha);

    Vulkan::Device &m_device;
    std::vector<uint8_t> m_vram;
    // Memória de paleta do GS: 512 entradas de 16 bits (as de 32 bits ocupam duas).
    uint16_t m_clut[512] = {};
    // Endereço de cada entrada de uma paleta CSM1 a partir de CBP (CT32, CT16 e
    // CT16S). O jogo recarrega a paleta a cada textura, então isto pesa.
    uint32_t m_csm1[3][256] = {};
    std::unordered_map<Key, std::string, KeyHash> m_files;
    std::unordered_set<uint32_t> m_packBits;
    // Imagens já carregadas (nula: o arquivo não pôde ser lido).
    std::unordered_map<Key, Vulkan::ImageHandle, KeyHash> m_images;
    // DRA2_HD_LOG=1: escreve cada textura consultada, achada ou não.
    std::unordered_set<Key, KeyHash> m_logged;
    bool m_log = false;
};
