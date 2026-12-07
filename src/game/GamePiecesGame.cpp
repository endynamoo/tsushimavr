#include "game/GamePiecesGame.h"

#include <windows.h>

#include <cstring>
#include <string>

#include "common/Log.h"
#include "core/SigScan.h"

namespace tsv::pieces {
namespace {

// No C++ objects here: it must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The image's .text, from its own headers.
bool ImageText(uintptr_t base, uint32_t* begin, uint32_t* size, uint32_t* image) {
    IMAGE_DOS_HEADER dos{};
    if (!Read(base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS64 nt{};
    const uintptr_t ntAt = base + static_cast<uint32_t>(dos.e_lfanew);
    if (!Read(ntAt, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE) return false;
    *image = nt.OptionalHeader.SizeOfImage;
    const uintptr_t sections = ntAt + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                               nt.FileHeader.SizeOfOptionalHeader;
    for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER s{};
        if (!Read(sections + i * sizeof(IMAGE_SECTION_HEADER), &s, sizeof(s))) return false;
        if (std::memcmp(s.Name, ".text\0\0\0", 8) == 0) {
            *begin = s.VirtualAddress;
            *size = s.Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

}  // namespace

bool FindAll(const char* tag, const Piece* pieces, size_t n, Found* out) {
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    uint32_t textBegin = 0, textSize = 0, image = 0;
    for (size_t i = 0; i < n; ++i) out[i] = Found{};
    if (!base || !ImageText(base, &textBegin, &textSize, &image)) {
        Log("%s: the game's .text NOT read: none of its %zu pieces found", tag, n);
        return false;
    }
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (static_cast<uint64_t>(rva) + size > image) return nullptr;
        return reinterpret_cast<const uint8_t*>(base + rva);
    };
    const auto find = [&](const char* pattern) -> uint32_t {
        sigs::Pattern p;
        size_t where[2] = {};
        const size_t count = sigs::Parse(pattern, p)
                                 ? sigs::FindAll(reinterpret_cast<const uint8_t*>(base + textBegin),
                                                 textSize, p, where, 2)
                                 : 0;
        return count == 1 ? textBegin + static_cast<uint32_t>(where[0]) : 0;
    };
    int atPlace = 0, moved = 0;
    std::string missing;
    for (size_t i = 0; i < n; ++i) {
        const Piece& p = pieces[i];
        out[i] = Locate(p, fetch, find);
        const Found& f = out[i];
        if (!f.ok(p)) {
            if (!missing.empty()) missing += ", ";
            missing += p.name;
            Log("%s: %s NOT found (+0x%X on the pinned build)", tag, p.name, p.rva);
            continue;
        }
        if (f.moved) {
            ++moved;
            Log("%s: %s found by its pattern at +0x%X (not +0x%X)", tag, p.name, f.at, p.rva);
        } else {
            ++atPlace;
        }
        if (p.dataAt >= 0 && f.data != p.dataRva) {
            Log("%s: %s gives the global +0x%X (+0x%X on the pinned build)", tag, p.name, f.data,
                p.dataRva);
        }
    }
    const bool all = atPlace + moved == static_cast<int>(n);
    Log("%s: %d of %zu pieces of the game's code found (%d at their places, %d by their "
        "patterns)%s%s",
        tag, atPlace + moved, n, atPlace, moved, all ? "" : "; NOT found: ", missing.c_str());
    return all;
}

}  // namespace tsv::pieces
