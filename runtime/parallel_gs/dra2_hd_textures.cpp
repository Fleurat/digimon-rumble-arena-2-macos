#include "dra2_hd_textures.h"
#include "dra2_vram_upload.h"
#include "gs_util.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#define XXH_INLINE_ALL
#include "xxhash.h"

using namespace ParallelGS;

namespace
{
constexpr uint32_t kVramMask = Dra2HdTextures::kVramSize - 1;

unsigned bitsOf(uint32_t psm)
{
    switch (psm)
    {
    case PSMCT32: case PSMZ32: case PSMCT24: case PSMZ24: return psm == PSMCT24 || psm == PSMZ24 ? 24 : 32;
    case PSMCT16: case PSMCT16S: case PSMZ16: case PSMZ16S: return 16;
    case PSMT8: case PSMT8H: return 8;
    case PSMT4: case PSMT4HL: case PSMT4HH: return 4;
    default: return 0;
    }
}

bool parseHex(const std::string &text, uint64_t &value)
{
    if (text.empty() || text.size() > 16 || text.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
        return false;
    value = std::strtoull(text.c_str(), nullptr, 16);
    return true;
}

// "textura-paleta-bits" ou "textura-bits" (sem paleta).
bool parseName(const std::string &name, uint64_t &texture, uint64_t &clut, uint32_t &bits)
{
    const size_t first = name.find('-'), last = name.rfind('-');
    if (first == std::string::npos)
        return false;
    uint64_t low = 0;
    clut = 0;
    if (!parseHex(name.substr(0, first), texture) || !parseHex(name.substr(last + 1), low))
        return false;
    if (first != last && !parseHex(name.substr(first + 1, last - first - 1), clut))
        return false;
    bits = uint32_t(low) & ~(1u << 14);
    return true;
}

// Cor de 16 bits expandida como o GS faz, com o alfa vindo de TEXA.
uint32_t expand16(uint32_t c, const TEXABits &texa)
{
    const uint32_t r = (c & 0x1f) << 3, g = ((c >> 5) & 0x1f) << 3, b = ((c >> 10) & 0x1f) << 3;
    uint32_t a = (c & 0x8000) ? uint32_t(texa.TA1) : uint32_t(texa.TA0);
    if (!(c & 0xffff) && texa.AEM)
        a = 0;
    return r | (g << 8) | (b << 16) | (a << 24);
}

// Um bloco BC3 começa pelo alfa: dois extremos e 16 índices de 3 bits.
uint64_t alphaIndices(const uint8_t *block)
{
    uint64_t indices = 0;
    for (int i = 0; i < 6; i++)
        indices |= uint64_t(block[2 + i]) << (8 * i);
    return indices;
}

bool usesIndex7(uint64_t indices)
{
    for (int i = 0; i < 16; i++)
        if (((indices >> (3 * i)) & 7) == 7)
            return true;
    return false;
}

bool usesIndex6or7(uint64_t indices)
{
    for (int i = 0; i < 16; i++)
        if (((indices >> (3 * i)) & 7) >= 6)
            return true;
    return false;
}

uint32_t highestBlockAlpha(const uint8_t *block)
{
    // No modo de 6 valores (a0 <= a1), o índice 7 vale 255.
    if (block[0] <= block[1] && usesIndex7(alphaIndices(block)))
        return 255;
    return std::max(block[0], block[1]);
}

// Os 16 alfas de um bloco BC3: 8 valores entre os extremos, ou 6 mais 0 e 255.
void decodeBlockAlpha(const uint8_t *block, unsigned (&alpha)[16])
{
    const unsigned a0 = block[0], a1 = block[1];
    unsigned palette[8] = {a0, a1, 0, 0, 0, 0, 0, 255};
    for (unsigned i = 2; i < 8; i++)
    {
        if (a0 > a1)
            palette[i] = ((8 - i) * a0 + (i - 1) * a1) / 7;
        else if (i < 6)
            palette[i] = ((6 - i) * a0 + (i - 1) * a1) / 5;
    }
    const uint64_t indices = alphaIndices(block);
    for (int i = 0; i < 16; i++)
        alpha[i] = palette[(indices >> (3 * i)) & 7];
}

// Grava 16 alfas no modo de 8 valores (ou num valor só, se forem todos iguais).
void encodeBlockAlpha(uint8_t *block, const unsigned (&alpha)[16])
{
    unsigned low = 255, high = 0;
    for (unsigned value : alpha)
    {
        low = std::min(low, value);
        high = std::max(high, value);
    }
    block[0] = uint8_t(high);
    block[1] = uint8_t(low);
    uint64_t indices = 0;
    for (int i = 0; i < 16 && high > low; i++)
    {
        // 0 é o maior, 1 o menor, e 2 a 7 vão do maior ao menor em sétimos.
        const unsigned step = ((high - alpha[i]) * 7 + (high - low) / 2) / (high - low);
        const unsigned index = step == 0 ? 0 : step == 7 ? 1 : step + 1;
        indices |= uint64_t(index) << (3 * i);
    }
    for (int i = 0; i < 6; i++)
        block[2 + i] = uint8_t(indices >> (8 * i));
}

// Multiplica o alfa do bloco por numerador/denominador (até 1), sem mexer nas cores.
void scaleBlockAlpha(uint8_t *block, unsigned numerator, unsigned denominator)
{
    const auto scaled = [&](unsigned value) { return (value * numerator + denominator / 2) / denominator; };
    const unsigned a0 = block[0], a1 = block[1];
    const uint64_t indices = alphaIndices(block);
    // Interpolar e multiplicar dão o mesmo resultado, então basta mudar os
    // extremos, enquanto o bloco continuar no mesmo modo e sem usar o 0 e o 255
    // fixos do modo de 6 valores.
    const bool eight = a0 > a1;
    if ((eight && scaled(a0) > scaled(a1)) ||
        (!eight && !usesIndex6or7(indices)))
    {
        block[0] = uint8_t(scaled(a0));
        block[1] = uint8_t(scaled(a1));
        return;
    }
    unsigned alpha[16];
    decodeBlockAlpha(block, alpha);
    for (unsigned &value : alpha)
        value = scaled(value);
    encodeBlockAlpha(block, alpha);
}
} // namespace

Dra2HdTextures::Dra2HdTextures(Vulkan::Device &device) : m_device(device), m_vram(kVramSize)
{
    const char *log = std::getenv("DRA2_HD_LOG");
    m_log = log && *log && std::strcmp(log, "0");
    const uint32_t formats[3] = {PSMCT32, PSMCT16, PSMCT16S};
    for (int f = 0; f < 3; f++)
    {
        for (uint32_t i = 0; i < 256; i++)
        {
            // CSM1 troca os bits 3 e 4 do índice.
            const uint32_t s = (i & ~0x18u) | ((i & 0x08u) << 1) | ((i & 0x10u) >> 1);
            m_csm1[f][i] = swizzle_PS2(s & 15, s >> 4, 0, 1, formats[f], kVramMask) * (f ? 2 : 4);
        }
    }
}

std::unique_ptr<Dra2HdTextures> Dra2HdTextures::open(Vulkan::Device &device, const std::string &directory)
{
    namespace fs = std::filesystem;
    std::unique_ptr<Dra2HdTextures> pack(new Dra2HdTextures(device));
    std::error_code error;
    for (fs::recursive_directory_iterator it(directory, error), end; !error && it != end; it.increment(error))
    {
        const fs::path &path = it->path();
        Key key = {};
        if (path.extension() != ".dds" || !parseName(path.stem().string(), key.texture, key.clut, key.bits))
            continue;
        pack->m_files.emplace(key, path.string());
        pack->m_packBits.insert(key.bits);
    }
    if (pack->m_files.empty())
    {
        std::fprintf(stderr, "[dra2-hd] nenhuma textura em %s\n", directory.c_str());
        return nullptr;
    }
    std::fprintf(stderr, "[dra2-hd] %zu texturas HD em %s\n", pack->m_files.size(), directory.c_str());
    return pack;
}

uint32_t Dra2HdTextures::readPixel(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y) const
{
    const uint32_t at = swizzle_PS2(x & 2047, y & 2047, bp, bw, psm, kVramMask);
    auto word = [&] { uint32_t v; std::memcpy(&v, &m_vram[size_t(at) * 4], 4); return v; };
    switch (psm)
    {
    case PSMCT32: case PSMZ32: return word();
    case PSMCT24: case PSMZ24: return word() & 0xffffff;
    case PSMT8H: return word() >> 24;
    case PSMT4HL: return (word() >> 24) & 15;
    case PSMT4HH: return word() >> 28;
    case PSMT8: return m_vram[at];
    case PSMT4: return (m_vram[at >> 1] >> ((at & 1) * 4)) & 15;
    case PSMCT16: case PSMCT16S: case PSMZ16: case PSMZ16S:
    {
        uint16_t v;
        std::memcpy(&v, &m_vram[size_t(at) * 2], 2);
        return v;
    }
    default: return 0;
    }
}

void Dra2HdTextures::writePixel(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t value)
{
    const uint32_t at = swizzle_PS2(x & 2047, y & 2047, bp, bw, psm, kVramMask);
    auto merge = [&](uint32_t mask, uint32_t bits) {
        uint32_t v;
        std::memcpy(&v, &m_vram[size_t(at) * 4], 4);
        v = (v & ~mask) | (bits & mask);
        std::memcpy(&m_vram[size_t(at) * 4], &v, 4);
    };
    switch (psm)
    {
    case PSMCT32: case PSMZ32: merge(0xffffffffu, value); break;
    case PSMCT24: case PSMZ24: merge(0x00ffffffu, value); break;
    case PSMT8H: merge(0xff000000u, value << 24); break;
    case PSMT4HL: merge(0x0f000000u, value << 24); break;
    case PSMT4HH: merge(0xf0000000u, value << 28); break;
    case PSMT8: m_vram[at] = uint8_t(value); break;
    case PSMT4:
    {
        const unsigned shift = (at & 1) * 4;
        m_vram[at >> 1] = uint8_t((m_vram[at >> 1] & ~(15u << shift)) | ((value & 15) << shift));
        break;
    }
    case PSMCT16: case PSMCT16S: case PSMZ16: case PSMZ16S:
    {
        const uint16_t v = uint16_t(value);
        std::memcpy(&m_vram[size_t(at) * 2], &v, 2);
        break;
    }
    default: break;
    }
}

void Dra2HdTextures::upload(const BITBLTBUFBits &bitbltbuf, const TRXPOSBits &trxpos, const TRXREGBits &trxreg,
                            const void *data, size_t size)
{
    const uint32_t psm = bitbltbuf.DPSM, width = trxreg.RRW;
    const unsigned bits = bitsOf(psm);
    if (!width || !bits)
        return;
    const uint32_t height = uint32_t(std::min<uint64_t>(trxreg.RRH, uint64_t(size) * 8 / (uint64_t(width) * bits)));
    const uint32_t bp = bitbltbuf.DBP, bw = bitbltbuf.DBW, x = trxpos.DSAX, y = trxpos.DSAY;
    switch (psm)
    {
#define PAGED(format) \
    case format: dra2::uploadPaged<format>(m_vram.data(), data, bp, bw, x, y, width, height, kVramMask); break
        PAGED(PSMCT32);
        PAGED(PSMCT24);
        PAGED(PSMCT16);
        PAGED(PSMCT16S);
        PAGED(PSMT8);
        PAGED(PSMT4);
        PAGED(PSMT8H);
        PAGED(PSMT4HL);
        PAGED(PSMT4HH);
#undef PAGED
#define UPLOAD(format) \
    case format: vram_upload<format>(m_vram.data(), data, bp, bw, x, y, width, height, kVramMask); break
        UPLOAD(PSMZ32);
        UPLOAD(PSMZ24);
        UPLOAD(PSMZ16);
        UPLOAD(PSMZ16S);
#undef UPLOAD
    default: break;
    }
}

void Dra2HdTextures::local_copy(const BITBLTBUFBits &bitbltbuf, const TRXPOSBits &trxpos, const TRXREGBits &trxreg)
{
    const uint32_t width = trxreg.RRW, height = trxreg.RRH;
    std::vector<uint32_t> pixels(size_t(width) * height);
    for (uint32_t y = 0; y < height; y++)
        for (uint32_t x = 0; x < width; x++)
            pixels[size_t(y) * width + x] = readPixel(bitbltbuf.SPSM, bitbltbuf.SBP, bitbltbuf.SBW,
                                                      trxpos.SSAX + x, trxpos.SSAY + y);
    for (uint32_t y = 0; y < height; y++)
        for (uint32_t x = 0; x < width; x++)
            writePixel(bitbltbuf.DPSM, bitbltbuf.DBP, bitbltbuf.DBW, trxpos.DSAX + x, trxpos.DSAY + y,
                       pixels[size_t(y) * width + x]);
}

void Dra2HdTextures::load_clut(const TEX0Bits &tex0, const TEXCLUTBits &texclut)
{
    const uint32_t psm = tex0.PSM;
    const bool fourBit = psm == PSMT4 || psm == PSMT4HL || psm == PSMT4HH;
    const bool sixteenBit = tex0.CPSM == PSMCT16 || tex0.CPSM == PSMCT16S;
    const uint32_t format = sixteenBit ? uint32_t(tex0.CPSM) : uint32_t(PSMCT32);
    const uint32_t entries = fourBit ? 16 : 256;
    const uint32_t base = (uint32_t(tex0.CSA) & (sixteenBit ? 0x1f : 0x0f)) << 4;
    const bool linear = tex0.CSM != 0; // CSM2
    // CSM1 de 8 bits com paleta de 32: CSA só limita o que é recarregado.
    const bool suffix = !linear && !sixteenBit && !fourBit;
    const uint32_t *offsets = m_csm1[!sixteenBit ? 0 : format == PSMCT16 ? 1 : 2];
    const uint32_t start = uint32_t(tex0.CBP) * 256;
    for (uint32_t i = suffix ? base : 0; i < entries; i++)
    {
        uint32_t color = 0;
        if (!linear)
            std::memcpy(&color, &m_vram[(start + offsets[i]) & kVramMask], sixteenBit ? 2 : 4);
        else
            color = readPixel(format, tex0.CBP, texclut.CBW, uint32_t(texclut.COU) * 16 + i, texclut.COV);
        const uint32_t at = (suffix ? i : base + i) & (sixteenBit ? 0x1ff : 0xff);
        m_clut[at] = uint16_t(color);
        if (!sixteenBit)
            m_clut[at + 256] = uint16_t(color >> 16);
    }
}

unsigned Dra2HdTextures::readPalette(const TEX0Bits &tex0, const TEXABits &texa, uint32_t (&colors)[256]) const
{
    const uint32_t psm = tex0.PSM;
    unsigned count;
    if (psm == PSMT8 || psm == PSMT8H)
        count = 256;
    else if (psm == PSMT4 || psm == PSMT4HL || psm == PSMT4HH)
        count = 16;
    else
        return 0;
    const bool sixteenBit = tex0.CPSM == PSMCT16 || tex0.CPSM == PSMCT16S;
    const uint32_t base = (uint32_t(tex0.CSA) & (sixteenBit ? 0x1f : 0x0f)) << 4;
    for (unsigned i = 0; i < count; i++)
    {
        if (sixteenBit)
        {
            colors[i] = expand16(m_clut[(base + i) & 0x1ff], texa);
        }
        else
        {
            const uint32_t at = (base + i) & 0xff;
            colors[i] = m_clut[at] | (uint32_t(m_clut[at + 256]) << 16);
        }
    }
    return count;
}

uint64_t Dra2HdTextures::hashTexture(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t width, uint32_t height) const
{
    const auto layout = get_data_structure(psm);
    XXH3_state_t state;
    XXH3_INITSTATE(&state);
    XXH3_64bits_reset(&state);
    const bool highBits = psm == PSMT8H || psm == PSMT4HL || psm == PSMT4HH || psm == PSMCT24;
    if (width < layout.block_width || height < layout.block_height || highBits)
    {
        const bool indexed = psm == PSMT8 || psm == PSMT4 || psm == PSMT8H || psm == PSMT4HL || psm == PSMT4HH;
        std::vector<uint8_t> row(indexed ? width : width * 4);
        for (uint32_t y = 0; y < height; y++)
        {
            for (uint32_t x = 0; x < width; x++)
            {
                const uint32_t value = readPixel(psm, bp, bw, x, y);
                if (indexed)
                    row[x] = uint8_t(value);
                else
                    std::memcpy(&row[x * 4], &value, 4);
            }
            XXH3_64bits_update(&state, row.data(), row.size());
        }
    }
    else
    {
        const unsigned bits = bitsOf(psm);
        for (uint32_t y = 0; y < height; y += layout.block_height)
        {
            for (uint32_t x = 0; x < width; x += layout.block_width)
            {
                const uint32_t at = swizzle_PS2(x, y, bp, bw, psm, kVramMask);
                const uint32_t byte = bits == 32 ? at * 4 : bits == 16 ? at * 2 : bits == 8 ? at : at / 2;
                XXH3_64bits_update(&state, m_vram.data() + (byte & ~255u), 256);
            }
        }
    }
    return XXH3_64bits_digest(&state);
}

uint32_t Dra2HdTextures::highestAlpha(const TEX0Bits &tex0, uint32_t width, uint32_t height,
                                      const uint32_t *palette) const
{
    uint32_t highest = 0;
    for (uint32_t y = 0; y < height; y++)
    {
        for (uint32_t x = 0; x < width; x++)
        {
            const uint32_t value = readPixel(tex0.PSM, tex0.TBP0, tex0.TBW, x, y);
            highest = std::max(highest, (palette ? palette[value & 0xff] : value) >> 24);
        }
    }
    return highest;
}

Vulkan::ImageHandle Dra2HdTextures::load(const std::string &path, uint32_t originalAlpha)
{
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    const std::streamoff length = stream ? std::streamoff(stream.tellg()) : -1;
    if (length < 128)
        return {};
    std::vector<uint8_t> file(static_cast<size_t>(length));
    stream.seekg(0);
    stream.read(reinterpret_cast<char *>(file.data()), length);
    if (!stream || std::memcmp(file.data(), "DDS ", 4) || std::memcmp(file.data() + 84, "DXT5", 4))
        return {};
    uint32_t height, width;
    std::memcpy(&height, file.data() + 12, 4);
    std::memcpy(&width, file.data() + 16, 4);
    if (!width || !height || width > 4096 || height > 4096)
        return {};
    const size_t size = size_t((width + 3) / 4) * ((height + 3) / 4) * 16;
    if (file.size() < 128 + size)
        return {};
    uint8_t *blocks = file.data() + 128;

    // O pacote saiu de uma ampliação por IA, que às vezes passa do alfa do
    // original (de 3% a 80% nas texturas translúcidas, como rachaduras e brilhos).
    // O maior alfa volta ao do original, o que também cobre um pacote feito na
    // escala 0-255 para uma textura que o jogo usa de 0 a 128.
    uint32_t highest = 0;
    for (size_t at = 0; at < size; at += 16)
        highest = std::max(highest, highestBlockAlpha(blocks + at));
    const bool scale = highest > originalAlpha + originalAlpha / 10 + 2;
    if (scale)
        for (size_t at = 0; at < size; at += 16)
            scaleBlockAlpha(blocks + at, originalAlpha, highest);
    if (m_log)
        std::fprintf(stderr, "[dra2-hd]   %ux%u, alfa original %u, arquivo %u%s\n", width, height, originalAlpha,
                     highest, scale ? " (reduzido)" : "");

    // Sobe por um buffer: na cópia direta da memória (host image copy) de uma
    // textura comprimida, o driver AGX acusa "bytes_per_row >= used_bytes_per_row".
    Vulkan::BufferCreateInfo bufferInfo = {};
    bufferInfo.domain = Vulkan::BufferDomain::Host;
    bufferInfo.size = size;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    Vulkan::InitialImageBuffer staging = {};
    staging.buffer = m_device.create_buffer(bufferInfo, blocks);
    if (!staging.buffer)
        return {};
    VkBufferImageCopy copy = {};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {width, height, 1};
    staging.blits.push_back(copy);
    const auto info = Vulkan::ImageCreateInfo::immutable_2d_image(width, height, VK_FORMAT_BC3_UNORM_BLOCK);
    return m_device.create_image_from_staging_buffer(info, &staging);
}

Vulkan::ImageHandle Dra2HdTextures::replace(const TEX0Bits &tex0, const TEXABits &texa)
{
    const uint32_t psm = tex0.PSM;
    const uint32_t tw = std::min<uint32_t>(tex0.TW, 10), th = std::min<uint32_t>(tex0.TH, 10);
    Key key = {};
    key.bits = psm | (tw << 6) | (th << 10);
    if (psm == PSMCT24 || psm == PSMCT16 || psm == PSMCT16S)
        key.bits |= (uint32_t(texa.TA0) << 15) | (uint32_t(texa.AEM) << 23) | (uint32_t(texa.TA1) << 24);
    if (!m_log && !m_packBits.count(key.bits))
        return {};

    uint32_t palette[256];
    const unsigned colors = readPalette(tex0, texa, palette);
    if (colors)
        key.clut = XXH3_64bits(palette, colors * sizeof(uint32_t));
    const uint32_t width = 1u << tw, height = 1u << th;
    key.texture = hashTexture(psm, tex0.TBP0, tex0.TBW, width, height);

    const auto loaded = m_images.find(key);
    if (loaded != m_images.end())
        return loaded->second;

    const auto file = m_files.find(key);
    if (m_log && m_logged.insert(key).second)
        std::fprintf(stderr, "[dra2-hd] %s %llx-%llx-%08x %ux%u psm %u tbp %u\n",
                     file != m_files.end() ? "achada" : "falta", static_cast<unsigned long long>(key.texture),
                     static_cast<unsigned long long>(key.clut), key.bits, width, height, psm, uint32_t(tex0.TBP0));
    if (file == m_files.end())
        return {};

    Vulkan::ImageHandle image = load(file->second, highestAlpha(tex0, width, height, colors ? palette : nullptr));
    m_images.emplace(key, image);
    return image;
}
