#pragma once

// The Legends class efforts as a small Wwise bank of the mod's own, built at runtime from the
// player's own install (docs/SAMURAI-CREATOR-RESEARCH.md 11.5-11.8). Pure: no game or Windows code,
// tested by samurai_creator_selftest; the game's side is ClassBankGame.cpp (the file reads on a
// worker thread, AK::SoundEngine::LoadBankMemoryView / UnloadBank).
//
// Why: the class effort (event 0x0F446139) lives in `legends_mode_sound.sprig`, which story never
// loads, and a second category-0x23 package request can starve the audio manager's own (section 11.1).
// So the mod does what the game's bank handler (+0x5B3A60) does, for the effort alone: it hands a bank
// to Wwise itself. The bank holds only the 58 objects under the event (1 event, 1 action, 3 switch
// containers, 8 random containers, 44 sounds, 1 effect) and the 22 media they play (569 402 bytes),
// copied byte for byte from the Legends banks, so no object or media id is shared with a story bank
// (checked against single_player_sound, common_sound, core_common and init_sound: none) and the
// engine's duplicate path is never taken.
//
// The data's path [data, read 2026-12-18; build v1053.9.1110.1020's archives]:
//   cache_pc/psarc/gapack_misc_l.psarc
//     DSAR: "DSAR", u32 version (0x00010003), u32 chunk count, u32 header size, u64 total size; then a
//       chunk table of 0x20 bytes each {u64 offset out, u64 offset in the file, u32 size out, u32 size
//       in, u8 kind (3 = an LZ4 block, 0 = stored, 254 = padding)}; 256 KB chunks.
//     PSARC (big-endian), inside the DSAR's output: "PSAR", u32 version, "zlib", u32 TOC size, u32
//       entry size (30), u32 entries, u32 block size (64 KB), u32 flags; entries {16-byte MD5 of the
//       name, u32 first block, u40 size, u40 offset}, then the block sizes (u16; 0 = a whole raw block).
//       `/legends_mode_sound.sprig.xpps` (MD5 f5cd26b2...) is entry 470: 53 092 236 bytes at
//       1 286 209 536, every block stored raw.
//     KCAP (the package): "KCAP", ..., u32 at +0x28 the data start (0x18C), u32 at +0x2C the data size;
//       resource records (0x40 bytes) {u64 the resource's name hash, u32 its offset from the data start,
//       u32 0, u32 its size, ...}: the bank resource's [res+0x18] name hash, [res+0x20] data, [res+0x28]
//       size that +0x5B3A60 hands to LoadBankMemoryView.
//       Media bank 0xA3A71033 (record hash 0x0E0B08301C964F87): BKHD 28, DIDX 1277 x 12, DATA 51.6 MB.
//       Structure bank 0x6629D485 (record hash 0x1D32595D6EC522F1): BKHD 24, HIRC 6495 objects.
//   Wwise bank v135: chunks {4 tag, u32 size, payload}; BKHD {u32 version 135, u32 bank id, u32 language,
//   u32 alignment 16, u32 project 0x51F, padding}; DIDX {u32 media id, u32 offset in DATA, u32 size} x n;
//   DATA; HIRC {u32 count, then {u8 type, u32 size, body (u32 id first)} x count}. A sound's body: u32 id,
//   u32 plugin (0x00040001 Vorbis), u8 stream type (0 = in a bank), u32 source (media) id, u32 size, ...

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace tsv::classbank {

// --- What is taken ---------------------------------------------------------------------------------

inline constexpr const char* kArchive = "cache_pc\\psarc\\gapack_misc_l.psarc";
inline constexpr const char* kEntryName = "/legends_mode_sound.sprig.xpps";
inline constexpr uint8_t kEntryMd5[16] = {0xF5, 0xCD, 0x26, 0xB2, 0xCA, 0x45, 0x4B, 0x03,
                                          0xFB, 0x10, 0x9E, 0x23, 0x02, 0xD0, 0xC3, 0x3F};
inline constexpr uint64_t kMediaRecord = 0x0E0B08301C964F87ull;
inline constexpr uint32_t kMediaBank = 0xA3A71033;
inline constexpr uint64_t kStructRecord = 0x1D32595D6EC522F1ull;
inline constexpr uint32_t kStructBank = 0x6629D485;
inline constexpr uint32_t kBankVersion = 135;
inline constexpr uint32_t kOurBank = 0x2BF53ACE;  // FNV-1("genko_class_efforts"): no bank of the game's
inline constexpr uint32_t kVorbis = 0x00040001;

struct Wanted {
    uint32_t id;
    uint8_t type;  // HIRC type: 2 sound, 3 action, 4 event, 5 random, 6 switch, 17 effect
};
// The objects under the class effort, in the Legends bank's order (the attenuations 0x245E8F80 and
// 0x024334EC they use are in common_sound, always loaded: left out).
inline constexpr Wanted kObjects[] = {
    {0x07C9D481, 2},  {0x2F0CA7A7, 2},  {0x3249BCC5, 2},  {0x3516AE4A, 2},  {0x3900CB16, 2},  {0x194E636F, 5},
    {0x0FF1D20B, 2},  {0x173CE4BF, 2},  {0x1F11BBAD, 2},  {0x24F258F6, 2},  {0x334C5E18, 2},  {0x27D650A7, 5},
    {0x0033307F, 2},  {0x01986112, 2},  {0x02706FD7, 2},  {0x0FA37EE4, 2},  {0x1E662BAA, 2},  {0x2019AF89, 2},
    {0x28923E42, 5},  {0x0BE2255E, 2},  {0x17452C0C, 2},  {0x238978D6, 2},  {0x24340400, 2},  {0x2BA05F2C, 2},
    {0x2DBC3D0F, 2},  {0x2F087F80, 5},  {0x16084C21, 6},  {0x01195D1D, 2},  {0x10C3F503, 2},  {0x1C5750ED, 2},
    {0x2684E5F4, 2},  {0x3CFC23ED, 2},  {0x3E3A7B70, 2},  {0x073D33C4, 5},  {0x09BD50EE, 2},  {0x17FA042C, 2},
    {0x3A70556D, 2},  {0x3B558F83, 2},  {0x3D92C752, 2},  {0x22F7E969, 5},  {0x035C18FD, 2},  {0x0DAC3832, 2},
    {0x2DF2B78E, 2},  {0x301F0306, 2},  {0x3B476886, 2},  {0x23DA1864, 5},  {0x076027AE, 2},  {0x08D43AF5, 2},
    {0x0AFFEBA7, 2},  {0x19BC2F58, 2},  {0x27032557, 2},  {0x3B8EBDD4, 2},  {0x3B4DAC8D, 5},  {0x30AEDE5D, 6},
    {0x17AC7311, 6},  {0x22405F10, 17}, {0x06F35AE9, 3},  {0x0F446139, 4},
};
inline constexpr int kObjectCount = static_cast<int>(sizeof(kObjects) / sizeof(kObjects[0]));
inline constexpr int kExpectedMedia = 22;

// --- Little readers ----------------------------------------------------------------------------------

inline uint32_t U32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}
inline uint64_t U64(const uint8_t* p) {
    uint64_t v;
    std::memcpy(&v, p, 8);
    return v;
}
inline uint64_t BE(const uint8_t* p, int n) {
    uint64_t v = 0;
    for (int i = 0; i < n; ++i) v = (v << 8) | p[i];
    return v;
}
inline void Put32(std::vector<uint8_t>* out, uint32_t v) {
    const size_t at = out->size();
    out->resize(at + 4);
    std::memcpy(out->data() + at, &v, 4);
}
inline void PutTag(std::vector<uint8_t>* out, const char* tag, uint32_t size) {
    out->insert(out->end(), tag, tag + 4);
    Put32(out, size);
}

// --- LZ4 (a raw block, no frame: DSAR's kind 3) ----------------------------------------------------

// Decodes `n` bytes at `src` into exactly `dn` bytes at `dst`. False on any malformed input (every
// read and write bounds-checked).
inline bool Lz4Block(const uint8_t* src, size_t n, uint8_t* dst, size_t dn) {
    size_t i = 0, o = 0;
    while (i < n) {
        const uint8_t token = src[i++];
        size_t lit = token >> 4;
        if (lit == 15) {
            uint8_t b;
            do {
                if (i >= n) return false;
                b = src[i++];
                lit += b;
            } while (b == 255);
        }
        if (lit > n - i || lit > dn - o) return false;
        std::memcpy(dst + o, src + i, lit);
        i += lit;
        o += lit;
        if (i >= n) break;  // the last sequence has no match
        if (n - i < 2) return false;
        const size_t off = src[i] | (static_cast<size_t>(src[i + 1]) << 8);
        i += 2;
        if (off == 0 || off > o) return false;
        size_t len = token & 15;
        if (len == 15) {
            uint8_t b;
            do {
                if (i >= n) return false;
                b = src[i++];
                len += b;
            } while (b == 255);
        }
        len += 4;
        if (len > dn - o) return false;
        for (size_t k = 0; k < len; ++k, ++o) dst[o] = dst[o - off];  // may overlap: byte by byte
    }
    return o == dn;
}

// --- DSAR -------------------------------------------------------------------------------------------

// Reads `n` raw bytes of the archive file at `offset` (false: not readable).
using FileRead = std::function<bool(uint64_t offset, void* dst, size_t n)>;

struct DsarChunk {
    uint64_t outOffset = 0, fileOffset = 0;
    uint32_t outSize = 0, fileSize = 0;
    uint8_t kind = 0;
};

class Dsar {
public:
    // False (with `why`) when the file is not a DSAR archive this code knows.
    bool Open(const FileRead& read, const char** why) {
        read_ = read;
        uint8_t h[0x20];
        if (!read_(0, h, sizeof(h))) return Fail(why, "the archive's header is not readable");
        if (std::memcmp(h, "DSAR", 4) != 0) return Fail(why, "the archive is not a DSAR archive");
        const uint32_t count = U32(h + 8), headerSize = U32(h + 12);
        if (count == 0 || count > 1000000 || headerSize != 0x20u + count * 0x20u)
            return Fail(why, "the DSAR chunk table's size is not what this code knows");
        std::vector<uint8_t> t(static_cast<size_t>(count) * 0x20);
        if (!read_(0x20, t.data(), t.size())) return Fail(why, "the DSAR chunk table is not readable");
        chunks_.resize(count);
        for (uint32_t k = 0; k < count; ++k) {
            const uint8_t* e = t.data() + k * 0x20;
            DsarChunk& c = chunks_[k];
            c.outOffset = U64(e);
            c.fileOffset = U64(e + 8);
            c.outSize = U32(e + 16);
            c.fileSize = U32(e + 20);
            c.kind = e[24];
            if (k && c.outOffset < chunks_[k - 1].outOffset) return Fail(why, "the DSAR chunks are not in order");
        }
        return true;
    }
    // `n` bytes of the archive's output at `offset`. False if any chunk is unreadable, malformed or of a
    // kind this code does not know.
    bool Read(uint64_t offset, uint8_t* dst, size_t n) {
        while (n) {
            const int k = Find(offset);
            if (k < 0) return false;
            if (!Load(k)) return false;
            const DsarChunk& c = chunks_[k];
            const size_t at = static_cast<size_t>(offset - c.outOffset);
            const size_t take = n < c.outSize - at ? n : c.outSize - at;
            std::memcpy(dst, cache_.data() + at, take);
            dst += take;
            n -= take;
            offset += take;
        }
        return true;
    }
    size_t ChunkCount() const { return chunks_.size(); }
    uint32_t Decoded() const { return decoded_; }

private:
    static bool Fail(const char** why, const char* w) {
        if (why) *why = w;
        return false;
    }
    int Find(uint64_t offset) const {
        int lo = 0, hi = static_cast<int>(chunks_.size()) - 1, best = -1;
        while (lo <= hi) {
            const int mid = (lo + hi) / 2;
            if (chunks_[mid].outOffset <= offset) {
                best = mid;
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
        if (best < 0 || offset >= chunks_[best].outOffset + chunks_[best].outSize) return -1;
        return best;
    }
    bool Load(int k) {
        if (k == cached_) return true;
        const DsarChunk& c = chunks_[k];
        if (c.outSize == 0 || c.outSize > (64u << 20)) return false;
        cache_.assign(c.outSize, 0);
        if (c.kind == 0) {
            if (c.fileSize != c.outSize || !read_(c.fileOffset, cache_.data(), c.outSize)) return false;
        } else if (c.kind == 3) {
            if (c.fileSize == 0 || c.fileSize > (64u << 20)) return false;
            std::vector<uint8_t> in(c.fileSize);
            if (!read_(c.fileOffset, in.data(), in.size())) return false;
            if (!Lz4Block(in.data(), in.size(), cache_.data(), cache_.size())) return false;
        } else {
            return false;  // padding (254) or unknown: never part of a file
        }
        cached_ = k;
        ++decoded_;
        return true;
    }
    FileRead read_;
    std::vector<DsarChunk> chunks_;
    std::vector<uint8_t> cache_;
    int cached_ = -1;
    uint32_t decoded_ = 0;
};

// --- PSARC -------------------------------------------------------------------------------------------

struct Entry {
    uint64_t offset = 0, size = 0;
    uint32_t index = 0;
};

// Finds the entry whose name's MD5 is `md5`, and checks that every one of its blocks is stored raw
// (the only kind this code reads). `read(offset, dst, n)` reads the PSARC (the DSAR's output).
inline bool FindEntry(const std::function<bool(uint64_t, uint8_t*, size_t)>& read, const uint8_t md5[16],
                      Entry* out, const char** why) {
    uint8_t h[32];
    if (!read(0, h, 32)) return (*why = "the PSARC header is not readable", false);
    if (std::memcmp(h, "PSAR", 4) != 0) return (*why = "not a PSARC inside the DSAR", false);
    const uint32_t tocSize = static_cast<uint32_t>(BE(h + 12, 4)), entSize = static_cast<uint32_t>(BE(h + 16, 4)),
                   entries = static_cast<uint32_t>(BE(h + 20, 4)), blockSize = static_cast<uint32_t>(BE(h + 24, 4));
    if (entSize != 30 || entries == 0 || entries > 200000 || tocSize < 32 + entSize * entries || tocSize > (64u << 20) ||
        blockSize == 0)
        return (*why = "the PSARC table of contents is not what this code knows", false);
    std::vector<uint8_t> toc(tocSize - 32);
    if (!read(32, toc.data(), toc.size())) return (*why = "the PSARC table of contents is not readable", false);
    const int bsz = blockSize <= 65536 ? 2 : blockSize <= 16777216 ? 3 : 4;
    for (uint32_t i = 0; i < entries; ++i) {
        const uint8_t* e = toc.data() + static_cast<size_t>(i) * entSize;
        if (std::memcmp(e, md5, 16) != 0) continue;
        out->index = i;
        const uint32_t first = static_cast<uint32_t>(BE(e + 16, 4));
        out->size = BE(e + 20, 5);
        out->offset = BE(e + 25, 5);
        // The block sizes after the entries: 0 = a whole raw block; the last one raw is its remainder.
        const size_t sizesAt = static_cast<size_t>(entries) * entSize;
        const uint64_t blocks = (out->size + blockSize - 1) / blockSize;
        for (uint64_t b = 0; b < blocks; ++b) {
            const size_t at = sizesAt + static_cast<size_t>(first + b) * bsz;
            if (at + bsz > toc.size()) return (*why = "the entry's block sizes are past the table", false);
            const uint64_t z = BE(toc.data() + at, bsz);
            const uint64_t raw = b + 1 < blocks ? blockSize : out->size - b * blockSize;
            if (z != 0 && z != raw) return (*why = "the package is stored compressed in the PSARC (not read)", false);
        }
        return true;
    }
    return (*why = "the archive has no legends_mode_sound.sprig.xpps", false);
}

// --- KCAP (the package) and the banks in it ---------------------------------------------------------

struct Resource {
    uint64_t offset = 0;  // from the package's start
    uint32_t size = 0;
};

// The resource whose name hash is `record`, from the package's first bytes `head` (`total`: the
// package's size). Its record: {u64 hash, u32 offset from the data start, u32 0, u32 size}.
inline bool FindResource(const uint8_t* head, size_t n, uint64_t total, uint64_t record, Resource* out,
                         const char** why) {
    if (n < 0x30 || std::memcmp(head, "KCAP", 4) != 0) return (*why = "the package is not a KCAP package", false);
    const uint32_t dataStart = U32(head + 0x28);
    if (dataStart == 0 || dataStart >= total) return (*why = "the package's data start is not readable", false);
    int found = 0;
    for (size_t at = 0x30; at + 0x14 <= n; at += 4) {
        if (U64(head + at) != record) continue;
        const uint32_t off = U32(head + at + 8), zero = U32(head + at + 12), size = U32(head + at + 16);
        if (zero != 0 || size == 0 || dataStart + static_cast<uint64_t>(off) + size > total) continue;
        out->offset = dataStart + static_cast<uint64_t>(off);
        out->size = size;
        ++found;
    }
    if (found != 1) return (*why = found ? "the bank's record is there more than once" : "the bank's record is not there", false);
    return true;
}

struct Chunk {
    char tag[5] = {};
    uint32_t at = 0;  // the payload's offset in the bank
    uint32_t size = 0;
};

// A bank's chunks, which must fill it exactly; its version and id from BKHD.
inline bool Chunks(const uint8_t* bank, size_t n, std::vector<Chunk>* out, uint32_t* version, uint32_t* id) {
    out->clear();
    size_t at = 0;
    while (at < n) {
        if (n - at < 8) return false;
        Chunk c;
        std::memcpy(c.tag, bank + at, 4);
        for (int k = 0; k < 4; ++k)
            if (c.tag[k] < 'A' || c.tag[k] > 'Z') return false;
        c.size = U32(bank + at + 4);
        c.at = static_cast<uint32_t>(at + 8);
        if (c.size > n - at - 8) return false;
        out->push_back(c);
        at += 8 + c.size;
    }
    if (out->empty() || std::strcmp((*out)[0].tag, "BKHD") != 0 || (*out)[0].size < 8) return false;
    *version = U32(bank + (*out)[0].at);
    *id = U32(bank + (*out)[0].at + 4);
    return true;
}

struct Object {
    uint8_t type = 0;
    uint32_t id = 0;
    uint32_t at = 0;    // the record's offset (its type byte) in the bank
    uint32_t size = 0;  // the body's
};

// HIRC's objects (the chunk's payload at `p`, `n` bytes). False if they do not fill it exactly.
inline bool Hirc(const uint8_t* bank, uint32_t p, uint32_t n, std::vector<Object>* out) {
    out->clear();
    if (n < 4) return false;
    const uint32_t count = U32(bank + p);
    uint32_t at = p + 4;
    const uint32_t end = p + n;
    for (uint32_t k = 0; k < count; ++k) {
        if (end - at < 9) return false;
        Object o;
        o.type = bank[at];
        o.size = U32(bank + at + 1);
        if (o.size < 4 || o.size > end - at - 5) return false;
        o.id = U32(bank + at + 5);
        o.at = at;
        out->push_back(o);
        at += 5 + o.size;
    }
    return at == end;
}

struct Media {
    uint32_t id = 0, offset = 0, size = 0;  // offset in DATA's payload
};

// --- The bank of our own -----------------------------------------------------------------------------

struct Built {
    std::vector<uint8_t> bytes;
    int objects = 0, media = 0;
    uint32_t mediaBytes = 0;
};

// BKHD (the Legends media bank's, with our bank id and padded so DATA's payload is 16-aligned), DIDX,
// DATA (each media 16-aligned), HIRC (the objects' records verbatim, in the given order).
inline Built Build(const uint8_t* bkhd, uint32_t bkhdSize, const std::vector<std::pair<uint32_t, std::vector<uint8_t>>>& media,
                   const std::vector<std::vector<uint8_t>>& records) {
    Built b;
    std::vector<uint8_t>& o = b.bytes;
    const uint32_t didx = static_cast<uint32_t>(media.size() * 12);
    uint32_t head = bkhdSize < 20 ? 20 : bkhdSize;
    while ((8 + head + 8 + didx + 8) % 16) head += 4;
    PutTag(&o, "BKHD", head);
    const size_t bk = o.size();
    o.resize(bk + head, 0);
    std::memcpy(o.data() + bk, bkhd, bkhdSize < head ? bkhdSize : head);
    std::memcpy(o.data() + bk + 4, &kOurBank, 4);
    std::vector<Media> table;
    uint32_t data = 0;
    for (const auto& m : media) {
        data = (data + 15) & ~15u;
        table.push_back({m.first, data, static_cast<uint32_t>(m.second.size())});
        data += static_cast<uint32_t>(m.second.size());
        b.mediaBytes += static_cast<uint32_t>(m.second.size());
    }
    PutTag(&o, "DIDX", didx);
    for (const Media& m : table) {
        Put32(&o, m.id);
        Put32(&o, m.offset);
        Put32(&o, m.size);
    }
    PutTag(&o, "DATA", data);
    const size_t d0 = o.size();
    o.resize(d0 + data, 0);
    for (size_t k = 0; k < media.size(); ++k) {
        if (!media[k].second.empty()) std::memcpy(o.data() + d0 + table[k].offset, media[k].second.data(), media[k].second.size());
    }
    uint32_t hirc = 4;
    for (const auto& r : records) hirc += static_cast<uint32_t>(r.size());
    PutTag(&o, "HIRC", hirc);
    Put32(&o, static_cast<uint32_t>(records.size()));
    for (const auto& r : records) o.insert(o.end(), r.begin(), r.end());
    b.objects = static_cast<int>(records.size());
    b.media = static_cast<int>(media.size());
    return b;
}

// A sound's media: {plugin, stream type, source id} from its body (the record without type and size).
inline bool SoundSource(const uint8_t* body, uint32_t size, uint32_t* plugin, uint8_t* stream, uint32_t* source) {
    if (size < 13) return false;
    *plugin = U32(body + 4);
    *stream = body[8];
    *source = U32(body + 9);
    return true;
}

// --- The whole path, from the archive's bytes to our bank ---------------------------------------------

struct Report {
    bool ok = false;
    const char* why = "";
    uint32_t entryIndex = 0;
    uint64_t entryOffset = 0, entrySize = 0;
    uint64_t mediaBankAt = 0, structBankAt = 0;
    uint32_t mediaBankSize = 0, structBankSize = 0, structObjects = 0, mediaListed = 0;
    uint32_t chunksDecoded = 0;
    Built bank;
};

// `read`: the archive file's raw bytes. Every step checked; any failure: ok false and `why`.
inline Report Make(const FileRead& read) {
    Report r;
    Dsar d;
    if (!d.Open(read, &r.why)) return r;
    auto out = [&](uint64_t off, uint8_t* dst, size_t n) { return d.Read(off, dst, n); };
    Entry e;
    if (!FindEntry(out, kEntryMd5, &e, &r.why)) return r;
    r.entryIndex = e.index;
    r.entryOffset = e.offset;
    r.entrySize = e.size;
    std::vector<uint8_t> head(static_cast<size_t>(e.size < 0x4000 ? e.size : 0x4000));
    if (!d.Read(e.offset, head.data(), head.size())) return (r.why = "the package's head is not readable", r);
    Resource mr, sr;
    if (!FindResource(head.data(), head.size(), e.size, kMediaRecord, &mr, &r.why)) return r;
    if (!FindResource(head.data(), head.size(), e.size, kStructRecord, &sr, &r.why)) return r;
    r.mediaBankAt = mr.offset;
    r.mediaBankSize = mr.size;
    r.structBankAt = sr.offset;
    r.structBankSize = sr.size;
    // The structure bank, whole (383 KB).
    if (sr.size > (8u << 20)) return (r.why = "the structure bank is larger than expected", r);
    std::vector<uint8_t> sb(sr.size);
    if (!d.Read(e.offset + sr.offset, sb.data(), sb.size())) return (r.why = "the structure bank is not readable", r);
    std::vector<Chunk> ch;
    uint32_t ver = 0, id = 0;
    if (!Chunks(sb.data(), sb.size(), &ch, &ver, &id)) return (r.why = "the structure bank's chunks do not fill it", r);
    if (ver != kBankVersion || id != kStructBank) return (r.why = "the structure bank is not v135 0x6629D485", r);
    std::vector<Object> objs;
    bool hirc = false;
    for (const Chunk& c : ch) {
        if (std::strcmp(c.tag, "HIRC") == 0) hirc = Hirc(sb.data(), c.at, c.size, &objs);
    }
    if (!hirc) return (r.why = "the structure bank's HIRC does not parse", r);
    r.structObjects = static_cast<uint32_t>(objs.size());
    // The wanted objects, each once, of its type; the sounds' media.
    std::vector<std::vector<uint8_t>> records;
    std::vector<uint32_t> sources;
    for (const Wanted& w : kObjects) {
        const Object* found = nullptr;
        int n = 0;
        for (const Object& o : objs) {
            if (o.id == w.id) {
                found = &o;
                ++n;
            }
        }
        if (n != 1 || found->type != w.type) return (r.why = "an object of the class effort is missing or not of its type", r);
        records.emplace_back(sb.begin() + found->at, sb.begin() + found->at + 5 + found->size);
        if (w.type == 2) {
            uint32_t plugin = 0, source = 0;
            uint8_t stream = 0xFF;
            if (!SoundSource(sb.data() + found->at + 5, found->size, &plugin, &stream, &source) || plugin != kVorbis ||
                stream != 0)
                return (r.why = "a sound of the class effort is not an in-bank Vorbis sound", r);
            bool dup = false;
            for (uint32_t s : sources) dup = dup || s == source;
            if (!dup) sources.push_back(source);
        }
    }
    if (static_cast<int>(sources.size()) != kExpectedMedia) return (r.why = "the class effort's media count is not 22", r);
    // The media bank: its BKHD and DIDX (the first ~16 KB), then each wanted media from DATA.
    std::vector<uint8_t> mh(mr.size < 0x10000 ? mr.size : 0x10000);
    if (!d.Read(e.offset + mr.offset, mh.data(), mh.size())) return (r.why = "the media bank's head is not readable", r);
    if (std::memcmp(mh.data(), "BKHD", 4) != 0) return (r.why = "the media bank does not start with BKHD", r);
    const uint32_t bkhd = U32(mh.data() + 4);
    if (bkhd < 20 || bkhd > 64 || U32(mh.data() + 8) != kBankVersion || U32(mh.data() + 12) != kMediaBank)
        return (r.why = "the media bank is not v135 0xA3A71033", r);
    const uint32_t didxAt = 8 + bkhd;
    if (didxAt + 8 > mh.size() || std::memcmp(mh.data() + didxAt, "DIDX", 4) != 0)
        return (r.why = "the media bank has no DIDX after BKHD", r);
    const uint32_t didx = U32(mh.data() + didxAt + 4);
    const uint32_t dataAt = didxAt + 8 + didx;
    if (didx % 12 || dataAt + 8 > mh.size() || std::memcmp(mh.data() + dataAt, "DATA", 4) != 0)
        return (r.why = "the media bank's DIDX / DATA are not what this code knows", r);
    const uint32_t dataSize = U32(mh.data() + dataAt + 4);
    if (static_cast<uint64_t>(dataAt) + 8 + dataSize > mr.size) return (r.why = "the media bank's DATA overruns it", r);
    r.mediaListed = didx / 12;
    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> media;
    for (uint32_t s : sources) {
        bool got = false;
        for (uint32_t k = 0; k < didx / 12 && !got; ++k) {
            const uint8_t* m = mh.data() + didxAt + 8 + k * 12;
            if (U32(m) != s) continue;
            const uint32_t off = U32(m + 4), size = U32(m + 8);
            if (size == 0 || static_cast<uint64_t>(off) + size > dataSize || size > (4u << 20))
                return (r.why = "a media's place in DATA is out of range", r);
            std::vector<uint8_t> bytes(size);
            if (!d.Read(e.offset + mr.offset + dataAt + 8 + off, bytes.data(), size))
                return (r.why = "a media is not readable", r);
            media.emplace_back(s, std::move(bytes));
            got = true;
        }
        if (!got) return (r.why = "a media of the class effort is not in the media bank", r);
    }
    // Sorted by id, as the generator writes DIDX.
    for (size_t a = 1; a < media.size(); ++a)
        for (size_t b = a; b > 0 && media[b - 1].first > media[b].first; --b) std::swap(media[b - 1], media[b]);
    r.bank = Build(mh.data() + 8, bkhd, media, records);
    r.chunksDecoded = d.Decoded();
    r.ok = true;
    r.why = "built";
    return r;
}

// Checks a built bank the way the reader above reads one: our id, the chunk order, every object and
// media there. True when it is what Make should give.
inline bool Verify(const std::vector<uint8_t>& bank, int objects, int media, const char** why) {
    std::vector<Chunk> ch;
    uint32_t ver = 0, id = 0;
    if (!Chunks(bank.data(), bank.size(), &ch, &ver, &id)) return (*why = "its chunks do not fill it", false);
    if (ver != kBankVersion || id != kOurBank) return (*why = "its BKHD is not v135 with our id", false);
    if (ch.size() != 4 || std::strcmp(ch[1].tag, "DIDX") || std::strcmp(ch[2].tag, "DATA") || std::strcmp(ch[3].tag, "HIRC"))
        return (*why = "its chunks are not BKHD DIDX DATA HIRC", false);
    if (ch[2].at % 16) return (*why = "DATA's payload is not 16-aligned", false);
    if (static_cast<int>(ch[1].size / 12) != media) return (*why = "DIDX's count", false);
    for (uint32_t k = 0; k < ch[1].size / 12; ++k) {
        const uint8_t* m = bank.data() + ch[1].at + k * 12;
        if (U32(m + 4) % 16 || static_cast<uint64_t>(U32(m + 4)) + U32(m + 8) > ch[2].size)
            return (*why = "a media's place in DATA", false);
        if (k && U32(m) <= U32(m - 12)) return (*why = "DIDX is not sorted", false);
    }
    std::vector<Object> objs;
    if (!Hirc(bank.data(), ch[3].at, ch[3].size, &objs) || static_cast<int>(objs.size()) != objects)
        return (*why = "HIRC does not parse to the objects", false);
    *why = "a v135 bank of our own";
    return true;
}

}  // namespace tsv::classbank
