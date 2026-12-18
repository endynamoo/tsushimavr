#pragma once

// The memory gate (docs/MEMORY-SAFETY.md, 2026-12-18). The mod writes into the game's own heap
// objects; a pointer it REMEMBERS across frames (a static, a global, a member, an atomic) may be
// freed by the game meanwhile (a death, a load, a respawn, the title, a model swap, an enemy gone)
// and its memory given to another object. A write through it then corrupts that other object and
// the game crashes minutes later, far from the cause (bout 394: the tanto's joint 594 written into
// a freed tanto, the crash at +0xC007AC 3 minutes on).
//
// So every write through a remembered pointer goes through a GameObjectRef: the object's address,
// the vtable it had when the mod took it, and the world generation it was taken in. Write() and
// Read() ask Valid() first; Valid() is virtual, and each kind of remembered object inherits the
// base and adds its own live-list check (ListedRef: "is it still in the game's list I took it
// from"). A refused write writes nothing and logs one line per site (rate-limited): any refusal
// in normal play is a finding.
//
// FRESH writes (the address read from the game's live structures in the same call) and writes into
// the exe's image (never freed) need no ref: they go through the files' own SEH helpers, each one
// classified and counted in tests/memory_gate_selftest.cpp's allowlist, or through WriteFresh().
//
// Allocation-free: a ref is three words and a vtable pointer; the refusal table is fixed. The world
// generation is one atomic, bumped by the game side (GameWriteGame.cpp NoteWorld) on a death, a
// respawn, a load (a pause in images or a new hero), the title menu and a model swap (RigMapGame).

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace tsv::game {

// --- The world generation ----------------------------------------------------------------------

// Starts at 1; never 0 (0 marks an empty ref).
uint32_t Generation();
// Any thread: the world changed under the mod (one log line with `why`). Returns the new one.
uint32_t BumpGeneration(const char* why);

// Jin's life as the hub reads it (RealHit.cpp JinState: comp life 0 alive, 2 downed, 3 dead).
enum class HeroLife : uint8_t { Unknown, Alive, Downed, Dead };

enum class WorldChange : uint8_t {
    None,
    ImageGap,      // no image of the main view for kGapMs: a load (or a long stall)
    HeroChanged,   // the main view's hero is another object than the last one seen (load, respawn, swap)
    TitleMenu,     // the title menu's camera came up (back to the title)
    Died,          // alive or downed -> dead
    Back,          // dead -> alive (the respawn)
};
const char* WorldChangeName(WorldChange c);

// Pure: one call per image of the main view; what (if anything) changed the world since the last.
// `jin` 0 = not known this image (a cutscene, the menu): no change by itself.
class WorldWatch {
public:
    static constexpr uint64_t kGapMs = 1500;
    WorldChange Update(uintptr_t jin, bool menu, HeroLife life, uint64_t nowMs);

private:
    bool seen_ = false;
    uintptr_t jin_ = 0;  // the last nonzero hero
    bool menu_ = false;
    HeroLife life_ = HeroLife::Unknown;  // the last known
    uint64_t lastMs_ = 0;
};

// --- Raw access (SEH-guarded; the only raw writer of the gate) -----------------------------------

bool RawRead(uintptr_t at, void* out, size_t size);
bool RawWrite(uintptr_t at, const void* bytes, size_t size);

// The thin path for FRESH addresses (read from the game's live structures in this same call) and
// for the exe's own image: no guard beyond the fault catch. Never for a remembered address.
inline bool WriteFresh(uintptr_t at, const void* bytes, size_t size) {
    return at >= 0x10000 && RawWrite(at, bytes, size);
}

// --- The refusal log -----------------------------------------------------------------------------

// One line per refusal at `site`, the first always, then at most one per 10 s per site with the
// count since (a fixed table of 64 sites; past that, all share one line's limit).
void NoteRefusal(const char* site, const char* kind, uintptr_t address, uintptr_t vtable, uint32_t takenIn,
                 const char* why);
// For the selftest: refusals since the start, all sites.
uint64_t RefusalCount();

// --- Remembered objects --------------------------------------------------------------------------

// A remembered game object: its address, the vtable it had when taken (0: a plain struct without
// one, then only the generation guards it) and the generation it was taken in. Not thread-safe by
// itself: one owner thread, or the owner's lock around Take/Write/Reset.
class GameObjectRef {
public:
    GameObjectRef() = default;
    virtual ~GameObjectRef() = default;
    GameObjectRef(const GameObjectRef&) = default;
    GameObjectRef& operator=(const GameObjectRef&) = default;

    // Remembers `object` with its vtable as read now. `expectedVtable` nonzero: refused (and the
    // ref left empty) unless it is that. False when `object` is 0 or its vtable is unreadable.
    bool Take(uintptr_t object, uintptr_t expectedVtable = 0);
    // A plain struct (no vtable at +0): the generation alone guards it.
    bool TakePlain(uintptr_t object);
    void Reset();

    uintptr_t Address() const { return address_; }
    uintptr_t Vtable() const { return vtable_; }
    uint32_t TakenIn() const { return generation_; }
    bool Empty() const { return address_ == 0; }
    explicit operator bool() const { return address_ != 0; }

    // Whether a write into it is safe now. `why` (if given): the reason when not. The base: taken,
    // its vtable still the same, and the world generation unchanged since the take. A kind with a
    // live list of its own overrides this (ListedRef).
    virtual bool Valid(const char** why = nullptr) const;
    // Its kind, for the refusal line.
    virtual const char* Kind() const { return "object"; }

    // Valid(), with a refusal logged at `site` when not: for a game call on the object (a write by
    // proxy) or a block of writes that must go all together.
    bool Allow(const char* site) const;

    // Through Valid(): `size` bytes at +`offset`. A refusal writes nothing and is logged at `site`.
    bool Write(size_t offset, const void* bytes, size_t size, const char* site) const;
    template <typename T>
    bool WriteValue(size_t offset, const T& value, const char* site) const {
        return Write(offset, &value, sizeof(T), site);
    }
    // Through Valid() too (quietly): false when not valid or unreadable.
    bool Read(size_t offset, void* out, size_t size) const;
    template <typename T>
    bool ReadValue(size_t offset, T* out) const {
        return Read(offset, out, sizeof(T));
    }

protected:
    // Taken, and (when it had one) its vtable still the one taken.
    bool Live(const char** why) const;
    bool SameGeneration(const char** why) const;

private:
    uintptr_t address_ = 0;
    uintptr_t vtable_ = 0;
    uint32_t generation_ = 0;
    bool plain_ = false;
};

// A remembered object the game also keeps in a list the mod can read again (the hero's carried
// things, the enemies...): valid while its vtable holds AND `Listed(address)` still finds it. The
// list is the authority, so it stays valid across a generation bump while the game still has it
// (a carried thing survives a load screen's pause; a freed one leaves the list).
template <bool (*Listed)(uintptr_t)>
class ListedRef : public GameObjectRef {
public:
    bool Valid(const char** why = nullptr) const override {
        if (!Live(why)) return false;
        if (!Listed(Address())) {
            if (why) *why = "no longer in the game's live list it was taken from";
            return false;
        }
        return true;
    }
};

// A part of a remembered object that the object points to (a pawn's comp, a holder): valid while
// its owner is valid AND the owner's pointer at +`link` still names this part (read again). The
// part may have no vtable of its own. The owner must outlive the part ref (both statics, say).
class PartRef : public GameObjectRef {
public:
    bool TakePart(uintptr_t part, const GameObjectRef& owner, size_t link) {
        owner_ = &owner;
        link_ = link;
        return TakePlain(part);
    }
    bool Valid(const char** why = nullptr) const override {
        if (!owner_ || !owner_->Valid(why)) {
            if (why && !owner_) *why = "no owner taken";
            return false;
        }
        uintptr_t now = 0;
        if (!Address() || !owner_->Read(link_, &now, sizeof(now)) || now != Address()) {
            if (why) *why = "its owner no longer points to it";
            return false;
        }
        return true;
    }
    const char* Kind() const override { return "part of a remembered object"; }

private:
    const GameObjectRef* owner_ = nullptr;
    size_t link_ = 0;
};

}  // namespace tsv::game
