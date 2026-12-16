#pragma once

// A small PNG writer of the mod's own (hud.txt snapshot, xr/HudSnapshot.h): 8-bit RGBA, one
// IDAT, the rows filtered per row (the least sum of differences, as libpng's heuristic) and
// packed with deflate's fixed Huffman codes over a hashed LZ77 (RFC 1950/1951, PNG spec 1.2).
// No third-party code. Header only and no Windows code, so the selftest can use it.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace tsv::png {

inline uint32_t Crc32(const uint8_t* data, size_t size, uint32_t crc = 0) {
    struct Table {
        uint32_t v[256];
        Table() {
            for (uint32_t n = 0; n < 256; ++n) {
                uint32_t c = n;
                for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                v[n] = c;
            }
        }
    };
    static const Table table;  // made once, thread-safe (C++11 statics)
    crc = ~crc;
    for (size_t i = 0; i < size; ++i) crc = table.v[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

inline uint32_t Adler32(const uint8_t* data, size_t size) {
    uint32_t a = 1, b = 0;
    while (size) {
        const size_t n = size < 5552 ? size : 5552;
        for (size_t i = 0; i < n; ++i) {
            a += data[i];
            b += a;
        }
        a %= 65521u;
        b %= 65521u;
        data += n;
        size -= n;
    }
    return (b << 16) | a;
}

// Bits written least significant first (RFC 1951 3.1.1).
class BitWriter {
public:
    explicit BitWriter(std::vector<uint8_t>& out) : out_(out) {}
    void Bits(uint32_t value, int count) {
        acc_ |= static_cast<uint64_t>(value) << fill_;
        fill_ += count;
        while (fill_ >= 8) {
            out_.push_back(static_cast<uint8_t>(acc_));
            acc_ >>= 8;
            fill_ -= 8;
        }
    }
    // A Huffman code, given most significant bit first.
    void Code(uint32_t code, int length) {
        uint32_t reversed = 0;
        for (int i = 0; i < length; ++i) reversed |= ((code >> i) & 1u) << (length - 1 - i);
        Bits(reversed, length);
    }
    void Flush() {
        if (fill_ > 0) out_.push_back(static_cast<uint8_t>(acc_));
        acc_ = 0;
        fill_ = 0;
    }

private:
    std::vector<uint8_t>& out_;
    uint64_t acc_ = 0;
    int fill_ = 0;
};

inline constexpr uint16_t kLengthBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                             31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
inline constexpr uint8_t kLengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                             2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
inline constexpr uint16_t kDistBase[30] = {1,    2,    3,    4,    5,    7,     9,     13,    17,    25,
                                           33,   49,   65,   97,   129,  193,   257,   385,   513,   769,
                                           1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
inline constexpr uint8_t kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                           6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

// The fixed literal/length code (RFC 1951 3.2.6).
inline void FixedSymbol(BitWriter& bits, int symbol) {
    if (symbol <= 143) bits.Code(0x30 + symbol, 8);
    else if (symbol <= 255) bits.Code(0x190 + (symbol - 144), 9);
    else if (symbol <= 279) bits.Code(symbol - 256, 7);
    else bits.Code(0xC0 + (symbol - 280), 8);
}

// zlib stream (RFC 1950) of `data`: one final fixed-Huffman block.
inline std::vector<uint8_t> Zlib(const uint8_t* data, size_t size) {
    std::vector<uint8_t> out;
    out.reserve(size / 4 + 64);
    out.push_back(0x78);
    out.push_back(0x01);
    BitWriter bits(out);
    bits.Bits(1, 1);  // BFINAL
    bits.Bits(1, 2);  // BTYPE 01: fixed codes
    constexpr int kHashBits = 15;
    constexpr size_t kWindow = 32768;
    constexpr int kChain = 16;
    std::vector<int32_t> head(size_t(1) << kHashBits, -1);
    std::vector<int32_t> prev(kWindow, -1);
    uint8_t lengthCode[259] = {};
    for (int c = 0; c < 29; ++c) {
        const int top = c + 1 < 29 ? kLengthBase[c + 1] : 259;
        for (int l = kLengthBase[c]; l < top && l <= 258; ++l) lengthCode[l] = static_cast<uint8_t>(c);
    }
    lengthCode[258] = 28;
    const auto hash = [&](size_t i) {
        const uint32_t v = data[i] | (data[i + 1] << 8) | (data[i + 2] << 16);
        return (v * 2654435761u) >> (32 - kHashBits);
    };
    const auto insert = [&](size_t i) {
        if (i + 2 >= size) return;
        const uint32_t h = hash(i);
        prev[i % kWindow] = head[h];
        head[h] = static_cast<int32_t>(i);
    };
    size_t i = 0;
    while (i < size) {
        int bestLength = 0;
        size_t bestDist = 0;
        if (i + 2 < size) {
            int32_t candidate = head[hash(i)];
            const size_t most = size - i < 258 ? size - i : 258;
            for (int chain = 0; chain < kChain && candidate >= 0; ++chain) {
                const size_t c = static_cast<size_t>(candidate);
                if (i - c > kWindow - 1) break;
                size_t l = 0;
                while (l < most && data[c + l] == data[i + l]) ++l;
                if (static_cast<int>(l) > bestLength) {
                    bestLength = static_cast<int>(l);
                    bestDist = i - c;
                    if (l == most) break;
                }
                const int32_t next = prev[c % kWindow];
                if (next >= candidate) break;  // the slot was reused: older than the window
                candidate = next;
            }
        }
        if (bestLength >= 3) {
            const int lc = lengthCode[bestLength];
            FixedSymbol(bits, 257 + lc);
            if (kLengthExtra[lc]) bits.Bits(bestLength - kLengthBase[lc], kLengthExtra[lc]);
            int dc = 29;
            while (kDistBase[dc] > bestDist) --dc;
            bits.Code(static_cast<uint32_t>(dc), 5);
            if (kDistExtra[dc]) bits.Bits(static_cast<uint32_t>(bestDist - kDistBase[dc]), kDistExtra[dc]);
            for (int k = 0; k < bestLength; ++k) insert(i + k);
            i += static_cast<size_t>(bestLength);
        } else {
            FixedSymbol(bits, data[i]);
            insert(i);
            ++i;
        }
    }
    FixedSymbol(bits, 256);  // end of block
    bits.Flush();
    const uint32_t adler = Adler32(data, size);
    out.push_back(static_cast<uint8_t>(adler >> 24));
    out.push_back(static_cast<uint8_t>(adler >> 16));
    out.push_back(static_cast<uint8_t>(adler >> 8));
    out.push_back(static_cast<uint8_t>(adler));
    return out;
}

inline uint8_t Paeth(int a, int b, int c) {
    const int p = a + b - c;
    const int pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return static_cast<uint8_t>(a);
    if (pb <= pc) return static_cast<uint8_t>(b);
    return static_cast<uint8_t>(c);
}

// The filtered scanlines (a filter byte, then the row), each row by the filter of the least
// sum of |signed byte| (PNG spec 12.8).
inline std::vector<uint8_t> FilterRows(const uint8_t* rgba, uint32_t width, uint32_t height, size_t stride) {
    const size_t row = static_cast<size_t>(width) * 4;
    std::vector<uint8_t> out((row + 1) * height);
    std::vector<uint8_t> trial(row);
    std::vector<uint8_t> zero(row, 0);
    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t* cur = rgba + stride * y;
        const uint8_t* up = y ? rgba + stride * (y - 1) : zero.data();
        uint8_t* dst = out.data() + (row + 1) * y;
        long best = -1;
        for (int f = 0; f < 5; ++f) {
            long sum = 0;
            for (size_t x = 0; x < row; ++x) {
                const int a = x >= 4 ? cur[x - 4] : 0;
                const int b = up[x];
                const int c = x >= 4 ? up[x - 4] : 0;
                int v = cur[x];
                switch (f) {
                    case 1: v -= a; break;
                    case 2: v -= b; break;
                    case 3: v -= (a + b) >> 1; break;
                    case 4: v -= Paeth(a, b, c); break;
                    default: break;
                }
                trial[x] = static_cast<uint8_t>(v);
                sum += static_cast<int8_t>(trial[x]) < 0 ? -static_cast<int8_t>(trial[x]) : trial[x];
            }
            if (best < 0 || sum < best) {
                best = sum;
                dst[0] = static_cast<uint8_t>(f);
                std::memcpy(dst + 1, trial.data(), row);
            }
        }
    }
    return out;
}

inline void Chunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, size_t size) {
    const uint32_t n = static_cast<uint32_t>(size);
    const uint8_t length[4] = {static_cast<uint8_t>(n >> 24), static_cast<uint8_t>(n >> 16),
                               static_cast<uint8_t>(n >> 8), static_cast<uint8_t>(n)};
    out.insert(out.end(), length, length + 4);
    const size_t at = out.size();
    out.insert(out.end(), type, type + 4);
    if (size) out.insert(out.end(), data, data + size);
    const uint32_t crc = Crc32(out.data() + at, size + 4);
    const uint8_t tail[4] = {static_cast<uint8_t>(crc >> 24), static_cast<uint8_t>(crc >> 16),
                             static_cast<uint8_t>(crc >> 8), static_cast<uint8_t>(crc)};
    out.insert(out.end(), tail, tail + 4);
}

// A whole PNG file of an 8-bit RGBA image (straight alpha), rows `stride` bytes apart.
inline std::vector<uint8_t> Encode(const uint8_t* rgba, uint32_t width, uint32_t height, size_t stride) {
    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    const uint8_t ihdr[13] = {static_cast<uint8_t>(width >> 24),  static_cast<uint8_t>(width >> 16),
                              static_cast<uint8_t>(width >> 8),   static_cast<uint8_t>(width),
                              static_cast<uint8_t>(height >> 24), static_cast<uint8_t>(height >> 16),
                              static_cast<uint8_t>(height >> 8),  static_cast<uint8_t>(height),
                              8, 6, 0, 0, 0};  // 8 bits, RGBA, deflate, adaptive filters, no interlace
    Chunk(out, "IHDR", ihdr, sizeof(ihdr));
    const std::vector<uint8_t> rows = FilterRows(rgba, width, height, stride);
    const std::vector<uint8_t> z = Zlib(rows.data(), rows.size());
    Chunk(out, "IDAT", z.data(), z.size());
    Chunk(out, "IEND", nullptr, 0);
    return out;
}

}  // namespace tsv::png
