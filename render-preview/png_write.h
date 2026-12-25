// Minimal PNG writer: 8-bit RGB, stored (uncompressed) deflate blocks.
// No dependencies, no Windows API, so it can be tested anywhere.
#pragma once

#include <cstdint>
#include <cstdio>
#include <vector>

namespace png {

inline uint32_t Crc32(const uint8_t* data, size_t length, uint32_t crc = 0xFFFFFFFFu) {
    for (size_t i = 0; i < length; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return crc;
}

inline void Put32(std::vector<uint8_t>& out, uint32_t value) {
    out.push_back(static_cast<uint8_t>(value >> 24));
    out.push_back(static_cast<uint8_t>(value >> 16));
    out.push_back(static_cast<uint8_t>(value >> 8));
    out.push_back(static_cast<uint8_t>(value));
}

inline void Chunk(std::vector<uint8_t>& out, const char type[4],
                  const std::vector<uint8_t>& data) {
    Put32(out, static_cast<uint32_t>(data.size()));
    size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    uint32_t crc = Crc32(out.data() + start, out.size() - start) ^ 0xFFFFFFFFu;
    Put32(out, crc);
}

// rgb: width * height * 3 bytes, top-down, 8 bits per channel.
inline bool Write(const char* path, int width, int height,
                  const std::vector<uint8_t>& rgb) {
    if (width <= 0 || height <= 0 ||
        rgb.size() != static_cast<size_t>(width) * height * 3) {
        return false;
    }

    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};

    std::vector<uint8_t> header;
    Put32(header, static_cast<uint32_t>(width));
    Put32(header, static_cast<uint32_t>(height));
    header.push_back(8);  // Bit depth.
    header.push_back(2);  // Colour type: truecolour RGB.
    header.push_back(0);  // Deflate.
    header.push_back(0);  // Adaptive filtering.
    header.push_back(0);  // No interlace.
    Chunk(out, "IHDR", header);

    // One filter byte (0 = none) before every row.
    const size_t stride = static_cast<size_t>(width) * 3 + 1;
    std::vector<uint8_t> raw;
    raw.reserve(stride * height);
    for (int y = 0; y < height; y++) {
        raw.push_back(0);
        const uint8_t* row = rgb.data() + static_cast<size_t>(y) * width * 3;
        raw.insert(raw.end(), row, row + static_cast<size_t>(width) * 3);
    }

    // zlib stream with stored blocks.
    std::vector<uint8_t> zlib = {0x78, 0x01};
    size_t offset = 0;
    while (offset < raw.size()) {
        size_t block = raw.size() - offset;
        if (block > 65535) {
            block = 65535;
        }
        bool last = offset + block == raw.size();
        zlib.push_back(last ? 1 : 0);
        zlib.push_back(static_cast<uint8_t>(block));
        zlib.push_back(static_cast<uint8_t>(block >> 8));
        zlib.push_back(static_cast<uint8_t>(~block));
        zlib.push_back(static_cast<uint8_t>(~block >> 8));
        zlib.insert(zlib.end(), raw.begin() + offset, raw.begin() + offset + block);
        offset += block;
    }

    uint32_t a = 1, b = 0;
    for (uint8_t byte : raw) {
        a = (a + byte) % 65521;
        b = (b + a) % 65521;
    }
    Put32(zlib, (b << 16) | a);

    Chunk(out, "IDAT", zlib);
    Chunk(out, "IEND", {});

    FILE* file = std::fopen(path, "wb");
    if (!file) {
        return false;
    }
    bool ok = std::fwrite(out.data(), 1, out.size(), file) == out.size();
    std::fclose(file);
    return ok;
}

}  // namespace png
