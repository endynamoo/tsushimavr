#pragma once

// The small-block heap's net (2026-12-12).
//
// Three crashes ended in the same three instructions of the game's small-block allocator
// (the global allocator at +0x199E338, its bins at [allocator + ((size + 7) >> 3) * 8 + 8]: a
// bin's free list head at +0x10, its count of blocks out at +0x18, its block size at +0x1C).
// Each pops the bin's head and reads the head's first 8 bytes, the next free block:
//   2026-12-11 17:02:42  +0xE944B5  bin 0x20,  next 0x3009400A800 (one byte of a link zeroed)
//   2026-12-11 17:23:21  +0xE944F6  bin 0x18,  next 0xD900
//   2026-12-12 10:08:53  +0xE949B5  bin 0x200, next 0xFFFFFFFFFFFFFFFF
// A free block's first 8 bytes were written after it was freed, so the list led nowhere. What
// wrote them is not in the dumps (they hold no heap pages). The net keeps the game going: at
// that read's access violation, with the bin's head still the unreadable value, the bin's list
// is dropped (head 0, the count put back) and the pop goes on as the game's own empty-list path
// (a new page). Every block on the dropped list was reachable only through the bad link, so
// nothing the game holds is lost. Logged with the bin, the value and the allocation's callers.
//
// No game or Windows code here: the selftest builds it.

#include <cstddef>
#include <cstdint>

namespace tsv::heapnet {

// The registers a site keeps the bin and the bad head in (CONTEXT's).
enum class Reg : uint8_t { Rax, Rbx, Rdx, Rdi, R8 };

struct Site {
    uintptr_t fault;   // the pop's read of the head's link: mov reg, [head]
    uintptr_t start;   // the code checked byte for byte, from here up to the fault's end
    const uint8_t* code;
    size_t codeSize;
    Reg bin;
    Reg head;
    uintptr_t emptyPath;  // the game's own "the list is empty" path of the same function
};

// +0xE94490 (r8 the bin, rax the head): lea rax,[rdx+7]; shr rax,3; mov r8,[rcx+rax*8+8];
// mov rax,[r8+0x10]; test rax,rax; jne; xor r9d,r9d; xor r8d,r8d; jmp +0xE98900;
// inc dword [r8+0x18]; mov rcx,[rax]   <- the fault
inline constexpr uint8_t kPopR8[] = {0x48, 0x8D, 0x42, 0x07, 0x48, 0xC1, 0xE8, 0x03, 0x4C, 0x8B, 0x44, 0xC1,
                                     0x08, 0x49, 0x8B, 0x40, 0x10, 0x48, 0x85, 0xC0, 0x75, 0x0B, 0x45, 0x33,
                                     0xC9, 0x45, 0x33, 0xC0, 0xE9, 0x4F, 0x44, 0x00, 0x00, 0x41, 0xFF, 0x40,
                                     0x18, 0x48, 0x8B, 0x08};
// +0xE944C0 (rdx the bin, rbx the head): mov [rsp+8],rbx; push rdi; sub rsp,0x20;
// mov rbx,[rdx+0x10]; movzx edi,r9b; mov rax,r8; test rbx,rbx; jne; (empty path +0xE944DA)
// ...; inc dword [rdx+0x18]; mov rax,[rbx]   <- the fault
inline constexpr uint8_t kPopRdx[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
                                      0x5A, 0x10, 0x41, 0x0F, 0xB6, 0xF9, 0x49, 0x8B, 0xC0, 0x48, 0x85, 0xDB,
                                      0x75, 0x19, 0x45, 0x33, 0xC9, 0x44, 0x0F, 0xB6, 0xC7, 0x48, 0x8B, 0xD0,
                                      0x48, 0x8B, 0x5C, 0x24, 0x30, 0x48, 0x83, 0xC4, 0x20, 0x5F, 0xE9, 0x0D,
                                      0x44, 0x00, 0x00, 0xFF, 0x42, 0x18, 0x48, 0x8B, 0x03};
// +0xE94980 (rdi the bin, rbx the head): mov [rsp+8],rbx; push rdi; sub rsp,0x20;
// lea rax,[rdx+7]; shr rax,3; mov rdi,[rcx+rax*8+8]; mov rbx,[rdi+0x10]; test rbx,rbx; jne;
// (empty path +0xE949A0) ...; inc dword [rdi+0x18]; mov rax,[rbx]   <- the fault
inline constexpr uint8_t kPopRdi[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8D,
                                      0x42, 0x07, 0x48, 0xC1, 0xE8, 0x03, 0x48, 0x8B, 0x7C, 0xC1, 0x08, 0x48,
                                      0x8B, 0x5F, 0x10, 0x48, 0x85, 0xDB, 0x75, 0x12, 0x45, 0x33, 0xC9, 0x48,
                                      0x8B, 0x5C, 0x24, 0x30, 0x48, 0x83, 0xC4, 0x20, 0x5F, 0xE9, 0x4E, 0x3F,
                                      0x00, 0x00, 0xFF, 0x47, 0x18, 0x48, 0x8B, 0x03};

// At each fault the registers the empty path uses are still the function's: the allocator
// (rcx), the size (rdx; rax at +0xE944C0's, which it moves to rdx) and the flag (r8b; dil).
inline constexpr Site kSites[] = {
    {0xE944B5, 0xE94490, kPopR8, sizeof(kPopR8), Reg::R8, Reg::Rax, 0xE944A6},
    {0xE944F6, 0xE944C0, kPopRdx, sizeof(kPopRdx), Reg::Rdx, Reg::Rbx, 0xE944DA},
    {0xE949B5, 0xE94980, kPopRdi, sizeof(kPopRdi), Reg::Rdi, Reg::Rbx, 0xE949A0},
};

// The fault's offset in the game's image: its site, or null.
inline const Site* SiteAt(uintptr_t rva) {
    for (const Site& s : kSites) {
        if (s.fault == rva) return &s;
    }
    return nullptr;
}

inline constexpr uint32_t kMostBlock = 0x400;  // the small-block allocator's largest size

// Whether the net drops the bin's list: the fault was a read (`readFault`) of the very address
// the head holds (`faultAddress`), the bin still has that head (`binHead`), and the bin's block
// size reads as a small block's. Anything else is not this crash: the game's own handling runs.
// A non-canonical address (the top 17 bits not all equal) faults as a general protection fault,
// which Windows reports as a read of 0xFFFFFFFFFFFFFFFF, whatever the address was.
inline bool NonCanonical(uint64_t a) { return a >= 0x0000800000000000ull && a < 0xFFFF800000000000ull; }
inline bool ShouldDrop(bool readFault, uint64_t faultAddress, uint64_t head, uint64_t binHead,
                       uint32_t blockSize) {
    const bool thisRead = faultAddress == head || (faultAddress == ~0ull && NonCanonical(head));
    return readFault && head != 0 && thisRead && binHead == head && blockSize > 0 &&
           blockSize <= kMostBlock && (blockSize & 7) == 0;
}

}  // namespace tsv::heapnet
