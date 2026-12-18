// Inventory v2 (docs/INVENTORY-3D.md): finds where the game's mesh records are in the player's own
// install, for tools/item_models/item_models_index.py. Reads only; writes nothing but its output.
//
// Finds 8-byte values (little-endian mesh hashes) in DSAR archives' decoded output and prints one
// line per place found: "<archive path> <offset in the decoded output> <name>". The values and
// their names come from a text file of "<hex value> <name>" lines (item_models_index.py --targets).
//
// Build (a Visual Studio x64 prompt):  cl /nologo /O2 /EHsc item_models_scan.cpp
// Run:  item_models_scan.exe targets.txt <game>\cache_pc\psarc\gapack_misc_c.psarc ... > hits.txt
//
// The DSAR's layout is the one src/game/ClassBank.h documents (0x20-byte chunk entries, LZ4 blocks).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

static bool Lz4(const uint8_t* src, size_t n, uint8_t* dst, size_t dn) {
    size_t i = 0, o = 0;
    while (i < n) {
        uint8_t t = src[i++];
        size_t lit = t >> 4;
        if (lit == 15) { uint8_t b; do { if (i >= n) return false; b = src[i++]; lit += b; } while (b == 255); }
        if (lit > n - i || lit > dn - o) return false;
        memcpy(dst + o, src + i, lit); i += lit; o += lit;
        if (i >= n) break;
        if (n - i < 2) return false;
        size_t off = src[i] | (size_t(src[i + 1]) << 8); i += 2;
        if (off == 0 || off > o) return false;
        size_t len = t & 15;
        if (len == 15) { uint8_t b; do { if (i >= n) return false; b = src[i++]; len += b; } while (b == 255); }
        len += 4;
        if (len > dn - o) return false;
        for (size_t k = 0; k < len; ++k) { dst[o] = dst[o - off]; ++o; }
    }
    return o == dn;
}

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: item_models_scan targets.txt archive.psarc...\n");
        return 2;
    }
    FILE* tf = fopen(argv[1], "r");
    if (!tf) return 2;
    std::vector<std::string> names;
    std::unordered_map<uint64_t, size_t> idx;
    char line[512];
    while (fgets(line, sizeof(line), tf)) {
        unsigned long long v;
        char nm[400];
        if (sscanf(line, "%llx %399s", &v, nm) == 2) {
            idx[v] = names.size();
            names.push_back(nm);
        }
    }
    fclose(tf);
    for (int a = 2; a < argc; ++a) {
        FILE* f = fopen(argv[a], "rb");
        if (!f) continue;
        uint8_t h[0x20];
        if (fread(h, 1, 0x20, f) != 0x20 || memcmp(h, "DSAR", 4) != 0) { fclose(f); continue; }
        uint32_t cnt;
        memcpy(&cnt, h + 8, 4);
        std::vector<uint8_t> tab(size_t(cnt) * 0x20);
        if (fread(tab.data(), 1, tab.size(), f) != tab.size()) { fclose(f); continue; }
        std::vector<uint8_t> in, out;
        for (uint32_t c = 0; c < cnt; ++c) {
            uint64_t oo, fo;
            uint32_t so, si;
            memcpy(&oo, &tab[c * 0x20], 8);
            memcpy(&fo, &tab[c * 0x20 + 8], 8);
            memcpy(&so, &tab[c * 0x20 + 16], 4);
            memcpy(&si, &tab[c * 0x20 + 20], 4);
            const uint8_t kind = tab[c * 0x20 + 24];
            if (kind != 3 && kind != 0) continue;
            in.resize(si);
            _fseeki64(f, (long long)fo, SEEK_SET);
            if (fread(in.data(), 1, si, f) != si) continue;
            out.resize(so);
            if (kind == 3) {
                if (!Lz4(in.data(), si, out.data(), so)) continue;
            } else {
                memcpy(out.data(), in.data(), so);
            }
            // (A value split over two chunks is missed: records are far smaller than a chunk and the
            // index takes any one place a record is found.)
            for (size_t p = 0; p + 8 <= so; ++p) {
                uint64_t v;
                memcpy(&v, &out[p], 8);
                auto it = idx.find(v);
                if (it != idx.end()) printf("%s %llu %s\n", argv[a], (unsigned long long)(oo + p), names[it->second].c_str());
            }
        }
        fclose(f);
        fflush(stdout);
    }
    return 0;
}
