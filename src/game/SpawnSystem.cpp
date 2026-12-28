// The mod's one spawn system, the game side (SpawnSystem.h has the rules and the design).
// The calls into the game and the retirement of members that never appear moved here from
// MoreEnemies.cpp (2026-12-09); every caller makes its members through Spawn.

#include "game/SpawnSystem.h"

#include <windows.h>

#include <safetyhook.hpp>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/HeapWatchGame.h"
#include "debug/DebugTools.h"
#include "game/AnimalKind.h"
#include "game/GroundRay.h"

namespace tsv::spawnsys {
namespace {

// The game's "defeat this member" (+0x9455A0; MoreEnemies.cpp checks its bytes with the
// horde's): nothing if its state (+0xA4) is 3; with a person, the person's own defeat; with
// none, the roster's member state setter (state 3). The member stays in the roster's list.

// The member's person (docs/SPAWN-NEVER-APPEARS.md): the roster's "make member i's person"
// (+0xB4BA50: +0xB941B0(manager, list[i], 1, 1), then [person+0x1670]+0x29C = -1), the person
// maker it calls, and the warp's placing calls (PLACE-JIN.md): SetWorldMatrix and the velocity
// and spin setters (vtable +0x178 / +0x180 of CStep, CStepSwap and CHero alike). Each checked
// byte for byte at SetGame.
constexpr uintptr_t kMemberPersonAt = 0xB4BA50;
constexpr uint8_t kMemberPersonCode[] = {
    0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x81, 0x20, 0x02, 0x00, 0x00, 0x41, 0xB9, 0x01, 0x00, 0x00,
    0x00, 0x48, 0x8B, 0x0D, 0x28, 0x90, 0x9B, 0x02, 0x45, 0x8B, 0xC1, 0x48, 0x63, 0xD2, 0x48, 0x8B,
    0x14, 0xD0, 0xE8, 0x39, 0x87, 0x04, 0x00, 0x48, 0x8B, 0xC8, 0x48, 0x85, 0xC0, 0x75, 0x05, 0x48,
    0x83, 0xC4, 0x28, 0xC3, 0x48, 0x8B, 0x80, 0x70, 0x16, 0x00, 0x00, 0x48, 0xC7, 0x80, 0x9C, 0x02,
    0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0x48, 0x8B, 0xC1, 0x48, 0x83, 0xC4, 0x28, 0xC3};
constexpr uintptr_t kPersonMakerAt = 0xB941B0;
constexpr uint8_t kPersonMakerCode[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57,
    0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x72, 0x40,
    0x4C, 0x8B, 0xF2, 0x48, 0x8B, 0x6A, 0x70};
constexpr uintptr_t kSetWorldMatrixAt = 0x93F2E0;
constexpr uint8_t kSetWorldMatrixCode[] = {0x40, 0x53, 0x48, 0x81, 0xEC, 0xC0, 0x00,
                                           0x00, 0x00, 0x48, 0x8B, 0x05};
constexpr uintptr_t kSetVelocityAt = 0x591F50, kSetSpinAt = 0x591F80;
constexpr uint8_t kSetterCode[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8};
constexpr uintptr_t kSlotVelocity = 0x178, kSlotSpin = 0x180;
constexpr uintptr_t kWorldMatrix = 0x150;  // an entity's world matrix (16 floats, rows)

// The encounter's rosters (docs/SPAWN-NEVER-APPEARS.md "The crash of 14:49"): [enc+0x740] with
// count +0x748, and [enc+0x758] with count +0x760 (+0x8B9430 tests both for null entries).
constexpr uintptr_t kRosterEncounter = 0x250;
constexpr uintptr_t kEncounterRosters = 0x740, kEncounterRosterCount = 0x748;
constexpr uintptr_t kEncounterReady = 0x758, kEncounterReadyCount = 0x760;
// A person's member (+0x6A01B0 sets it).
constexpr uintptr_t kPersonMember = 0x3E90;
// The backstop: the combat director's walk of its encounter's rosters (+0xA4B5A0) at its read of
// one roster (+0xA4B5F5 `mov rax,[rsi]; mov rbx,[rax+0x220]; movsxd rax,[rax+0x228]; lea
// rdi,[rbx+rax*8]`); a null roster goes on to the walk's next one (+0xA4BA08 `add rsi,8; mov
// [rsp+0x28],rsi; cmp rsi,rbp; jne`), where it would have crashed.
constexpr uintptr_t kDirectorRosterAt = 0xA4B5F5;
constexpr uint8_t kDirectorRosterCode[] = {0x48, 0x8B, 0x06, 0x48, 0x8B, 0x98, 0x20, 0x02, 0x00, 0x00, 0x48,
                                           0x63, 0x80, 0x28, 0x02, 0x00, 0x00, 0x48, 0x8D, 0x3C, 0xC3};
constexpr uintptr_t kDirectorNextAt = 0xA4BA08;
constexpr uint8_t kDirectorNextCode[] = {0x48, 0x83, 0xC6, 0x08, 0x48, 0x89, 0x74, 0x24, 0x28,
                                         0x48, 0x3B, 0xF5, 0x0F, 0x85};
// The second net (crash 12): the director's other walk of [encounter+0x740] (+0xA49CE0, from its
// update +0xA47070), at its read of one roster (+0xA49D20 `mov rax,[rsi]; mov rbx,[rax+0x220]`);
// a null roster goes on to the walk's next one (+0xA49E61 `add rsi,8; cmp rsi,rbp; jne`), the
// same place a roster with no members goes.
constexpr uintptr_t kWalkRosterAt = 0xA49D20;
constexpr uint8_t kWalkRosterCode[] = {0x48, 0x8B, 0x06, 0x48, 0x8B, 0x98, 0x20, 0x02, 0x00, 0x00};
constexpr uintptr_t kWalkNextAt = 0xA49E61;
constexpr uint8_t kWalkNextCode[] = {0x48, 0x83, 0xC6, 0x08, 0x48, 0x3B, 0xF5, 0x0F, 0x85};
// The script waits' net (crash 2026-12-11 16:43:54, after Jin's final death): the game's task
// pass (+0x6C83FA) posts event 0xA9 on the global dispatcher (+0x4E5580, +0x1CF2A30); a script's
// wait for it (vtable +0x1135D48, its handler +0x575780) turns its list of the script VM's ids
// into objects with the VM's id lookup (+0x716FF0, null for an id no longer in its table) and
// then reads each one's +0x108 (+0x7168A0) with no check: an id gone since it was listed read
// [0+0x108]. The game's own clean-up loop after it (+0x575A20) passes nulls over; this does the
// same at the read (+0x5759B0 `mov rsi,[rbx]; mov rcx,rsi; call +0x7168A0`): a null goes on to the
// loop's next entry (+0x575A0B `add rbx,8; cmp rbx,rdi; jne`).
constexpr uintptr_t kWaitObjectAt = 0x5759B0;
constexpr uint8_t kWaitObjectCode[] = {0x48, 0x8B, 0x33, 0x48, 0x8B, 0xCE, 0xE8, 0xE5, 0x0E, 0x1A, 0x00};
constexpr uintptr_t kWaitNextAt = 0x575A0B;
constexpr uint8_t kWaitNextCode[] = {0x48, 0x83, 0xC3, 0x08, 0x48, 0x3B, 0xDF, 0x75, 0x9C};

// The game's weak slots (+0x8427A0 registers `slot` with `holder` = object+0x10, +0x842890 takes it
// out; the end of the object, +0x848450, clears every slot still registered with it).
constexpr uintptr_t kWeakRegAt = 0x8427A0, kWeakUnregAt = 0x842890;
constexpr uint8_t kWeakRegCode[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48,
                                    0x83, 0xEC, 0x20, 0x48, 0x83, 0x39, 0x00};
constexpr uint8_t kWeakUnregCode[] = {0x4C, 0x8B, 0xCA, 0x48, 0x3B, 0x11, 0x75, 0x08,
                                      0x48, 0xC7, 0x01, 0x00, 0x00, 0x00, 0x00, 0xC3};
using WeakFn = void (*)(uintptr_t holder, uintptr_t* slot);
// The roster's destructor (its vtable +0x10, `+0xB499E0(roster, delete)`; +0x7E0560 calls it at
// count 0): crash 13's guard (RescuedRosters). The roster's "ended" bit is +0xE2 & 8.
constexpr uintptr_t kRosterFreeAt = 0xB499E0;
constexpr uint8_t kRosterFreeCode[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83,
                                       0xEC, 0x20, 0x8B, 0xDA, 0x48, 0x8B, 0xF9, 0xE8};
// The roster's per-member array (crash 13's root, SpawnSystem.h "The roster's per-member array"):
// at roster+0x180 (pointer; +0x188 count, +0x194 capacity; 16 bytes an entry). The game's resize
// (+0xB4D4F0(array, n): grows to exactly n, moves the entries, zero-fills the new ones), its own
// call at the request link (+0xB4C082 `lea rcx,[r15+0x90]; mov edx,[rax+0x228]; call +0xB4D4F0`:
// the array is the roster's +0xF0 part's +0x90), and the unchecked read (+0xB4C4C3 `shl rbx,4;
// add rbx,[rcx+0x90]`) in +0xB4C490(roster+0xF0, i), where the net is hooked (its entry).
constexpr uintptr_t kResizeSlotsAt = 0xB4D4F0;
constexpr uint8_t kResizeSlotsCode[] = {0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x5B, 0x18, 0x49, 0x89, 0x6B,
                                        0x20, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x40, 0x8B,
                                        0x41, 0x08, 0x48, 0x8B, 0xD9, 0x48, 0x63, 0xEA, 0x3B, 0xC5};
constexpr uintptr_t kGameResizeCallAt = 0xB4C082;
constexpr uint8_t kGameResizeCallCode[] = {0x49, 0x8D, 0x8F, 0x90, 0x00, 0x00, 0x00, 0x8B, 0x90,
                                           0x28, 0x02, 0x00, 0x00, 0xE8, 0x5C, 0x14, 0x00, 0x00};
constexpr uintptr_t kSlotReadAt = 0xB4C4C3;
constexpr uint8_t kSlotReadCode[] = {0x48, 0xC1, 0xE3, 0x04, 0x48, 0x03, 0x99, 0x90, 0x00, 0x00, 0x00};
constexpr uintptr_t kSlotNetAt = 0xB4C490;
constexpr uint8_t kSlotNetCode[] = {0x40, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x83, 0x79, 0x10, 0x00};
constexpr uintptr_t kRosterSlots = 0x180, kRosterSlotCount = 0x188;
constexpr uintptr_t kSlotPart = 0xF0;  // +0xB4C490's rcx: the roster's part; [part] = the roster
using ResizeSlotsFn = void (*)(uintptr_t array, int32_t count);
// The second out-of-bounds write (allies' rosters): +0xB4D920(roster, i) reads the save component
// (0x13) and, when +0xCA3E30(comp+0x20, i) (bounds-checked: -1 past its end) differs from the
// person's team, calls +0xCA3E50(comp+0x20, i, team), which writes 16 bytes at [comp+0x30]+i*16
// unchecked. The net at +0xB4D9A6 (`mov r8d,edi; lea rcx,[rbx+0x20]; mov edx,esi; call
// +0xCA3E50`, rbx = comp, esi = i) skips that write (and its dirty mark) to +0xB4D9C1 when i is
// past [comp+0x38], the component array's count.
constexpr uintptr_t kSaveWriteAt = 0xB4D9A6, kSaveWriteSkipTo = 0xB4D9C1;
constexpr uint8_t kSaveWriteCode[] = {0x44, 0x8B, 0xC7, 0x48, 0x8D, 0x4B, 0x20, 0x8B, 0xD6, 0xE8,
                                      0x9C, 0x64, 0x15, 0x00, 0xBA, 0x02, 0x00, 0x00, 0x00, 0x48,
                                      0x8B, 0xCB, 0xE8, 0x5F, 0xF6, 0xDD, 0xFF, 0x48, 0x85, 0xED};
constexpr uintptr_t kSaveReadAt = 0xCA3E30;
constexpr uint8_t kSaveReadCode[] = {0x85, 0xD2, 0x78, 0x14, 0x3B, 0x51, 0x18, 0x7D,
                                     0x0F, 0x48, 0x8B, 0x41, 0x10};
constexpr uintptr_t kSaveSlots = 0x30, kSaveSlotCount = 0x38;  // in the component (rbx)

// The save component's per-member arrays (SpawnSystem.h "The roster save component's per-member
// arrays"). Its lookup as +0xB4A640 does it (+0xB4A64F: [roster+0xB8] the entity, its kind byte +4
// against [+0x3496774], then +0x92DCA0(entity, 0x13, +0x7035C0())).
constexpr uintptr_t kSaveLookupAt = 0xB4A64F;
constexpr uint8_t kSaveLookupCode[] = {
    0x48, 0x8B, 0xB1, 0xB8, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xDA, 0x48, 0x8B, 0xF9, 0x48, 0x85, 0xF6, 0x74,
    0x7B, 0x0F, 0xB6, 0x05, 0x0C, 0xC1, 0x94, 0x02, 0x38, 0x46, 0x04, 0x75, 0x6F, 0xE8, 0x4E, 0x8F, 0xBB,
    0xFF, 0x4C, 0x8B, 0xC0, 0xBA, 0x13, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xCE, 0xE8, 0x1E, 0x36, 0xDE, 0xFF};
constexpr uintptr_t kRosterEntity = 0xB8;
constexpr uintptr_t kSaveEntityKindAt = 0x3496774;  // +0xB4A668 + 0x294C10C (in the bytes above)
constexpr int32_t kSaveComponentId = 0x13;
constexpr uintptr_t kWorldContextAt = 0x7035C0;
constexpr uint8_t kWorldContextCode[] = {0x48, 0x8D, 0x05, 0x99, 0x2B, 0xD9, 0x02, 0xC3};
constexpr uintptr_t kFindComponentAt = 0x92DCA0;
constexpr uint8_t kFindComponentCode[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24,
                                          0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x63, 0xDA};
using WorldContextFn = uintptr_t (*)();
using FindComponentFn = uintptr_t (*)(uintptr_t entity, int32_t id, uintptr_t context);
// The member bytes: +0x48 (pointer; +0x50 count, +0x5C capacity; 2 bytes a member). The game's own
// sizing loop (+0xB49D10: +0x6FF040(arr, n + 1), arr[n] = 0, ++n), checked for the layout; its grow
// (+0x6FF040(arr, n): capacity to at least n, the entries moved, with the game's allocator).
constexpr uintptr_t kSaveBytes = 0x48, kSaveByteCount = 0x50, kSaveByteCapacity = 0x5C;
constexpr uintptr_t kSaveSizeLoopAt = 0xB49D10;
constexpr uint8_t kSaveSizeLoopCode[] = {0x41, 0x8B, 0x57, 0x50, 0x49, 0x8D, 0x4F, 0x48, 0xFF, 0xC2, 0xE8,
                                         0x21, 0x53, 0xBB, 0xFF, 0x49, 0x63, 0x4F, 0x50, 0x48, 0x83, 0xC3,
                                         0x08, 0x49, 0x8B, 0x47, 0x48, 0x66, 0xC7, 0x04, 0x48, 0x00, 0x00,
                                         0x41, 0xFF, 0x47, 0x50, 0x48, 0x3B, 0xDF, 0x75, 0xD6};
constexpr uintptr_t kGrowBytesAt = 0x6FF040;
constexpr uint8_t kGrowBytesCode[] = {0x44, 0x8B, 0xC2, 0x4C, 0x8B, 0xC9, 0x3B, 0x51,
                                      0x14, 0x0F, 0x8E, 0x8D, 0x00, 0x00, 0x00};
// The save slots: the container at +0x20, its array +0x30 (count +0x38, capacity +0x44). The
// game's append (+0xCA3F9C: +0x5AC600(arr, capacity) reallocates to exactly that capacity and
// moves the entries; then {container, id, handle -1}), checked for the layout.
constexpr uintptr_t kSaveContainer = 0x20, kSaveSlotCapacity = 0x44;
constexpr uintptr_t kSaveAppendAt = 0xCA3F9C;
constexpr uint8_t kSaveAppendCode[] = {0x49, 0x8D, 0x4E, 0x10, 0xE8, 0x5B, 0x86, 0x90, 0xFF, 0x41, 0x8B,
                                       0x46, 0x18, 0x48, 0x63, 0xC8, 0x48, 0x83, 0xC3, 0x04, 0x49, 0x8B,
                                       0x46, 0x10, 0x48, 0x03, 0xC9, 0x4C, 0x89, 0x34, 0xC8, 0x89, 0x6C,
                                       0xC8, 0x08, 0xC7, 0x44, 0xC8, 0x0C, 0xFF, 0xFF, 0xFF, 0xFF};
constexpr uintptr_t kGrowSlotsAt = 0x5AC600;
constexpr uint8_t kGrowSlotsCode[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10,
                                      0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8D, 0x05, 0x1A, 0x22};
using GrowArrayFn = void (*)(uintptr_t array, int32_t count);
// The component's dirty mark (+0x92D020(comp, bits); bit 1 the byte count, bit 2 the save slots:
// what its writer +0xB4DDC0 sends), as +0xB4D9BC calls it after a save-slot write.
constexpr uintptr_t kDirtyAt = 0x92D020;
constexpr uint8_t kDirtyCode[] = {0x40, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x38, 0x80, 0x79, 0x16, 0x00};
using DirtyFn = void (*)(uintptr_t comp, int32_t bits);
// The state write (+0xB4DBF0's loop over every member, rsi = the component, rbx = 2 * index,
// rdi = the roster): the net at +0xB4DCBF (`mov rdx,[rsi+0x48]; movzx ecx,byte [rdx+rbx]; cmp ecx,
// eax; je; mov [rdx+rbx],al; ...`) grows first, or skips to the loop's next member (+0xB4DCDB).
constexpr uintptr_t kStateWriteAt = 0xB4DCBF, kStateWriteSkipTo = 0xB4DCDB;
constexpr uint8_t kStateWriteCode[] = {0x48, 0x8B, 0x56, 0x48, 0x0F, 0xB6, 0x0C, 0x1A, 0x3B, 0xC8,
                                       0x74, 0x10, 0x88, 0x04, 0x1A, 0x48, 0x8B, 0xCE, 0xBA, 0x04,
                                       0x00, 0x00, 0x00, 0xE8, 0x45, 0xF3, 0xDD, 0xFF};
// The flag write (+0xB4A640, rax = the component, edx = the index (-1: not in the list), rdi = the
// roster): the net at +0xB4A6B4 (`mov rax,[rax+0x48]; movzx r8d,byte [rbx+0xC6]; movsxd rcx,edx;
// cmp [rax+rcx*2+1],r8b; je; mov [rax+rcx*2+1],r8b; ...`) grows first, or skips to its end
// (+0xB4A6DC).
constexpr uintptr_t kFlagWriteAt = 0xB4A6B4, kFlagWriteSkipTo = 0xB4A6DC;
constexpr uint8_t kFlagWriteCode[] = {0x48, 0x8B, 0x40, 0x48, 0x44, 0x0F, 0xB6, 0x83, 0xC6, 0x00,
                                      0x00, 0x00, 0x48, 0x63, 0xCA, 0x44, 0x38, 0x44, 0x48, 0x01,
                                      0x74, 0x12, 0x44, 0x88, 0x44, 0x48, 0x01, 0xBA, 0x08, 0x00,
                                      0x00, 0x00, 0x49, 0x8B, 0xC9, 0xE8, 0x44, 0x29, 0xDE, 0xFF};

// Every counted object of the game (rosters, encounters) carries this word at +0xC (+0x7E03F0).
constexpr uint32_t kObjectMagic = 0xBEDFAD96;

// The kind's character record (+0xB93AD0(manager, kind, 1): a lookup, the person maker's first
// step): its template at +8, or +0x10 for a member whose +0x68 is 1 (+0x945630).
constexpr uintptr_t kKindRecordAt = 0xB93AD0;
constexpr uint8_t kKindRecordCode[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
                                       0xDA, 0x48, 0x8B, 0xF9, 0x48, 0x83, 0xFA, 0xFF, 0x0F, 0x84};
using KindRecordFn = uintptr_t (*)(uintptr_t manager, uint64_t kind, int32_t flag);

// The game's end of an entity and its tree (+0x849E30), what the world's teardown calls for each
// root entity (+0x9A0AA4).
constexpr uintptr_t kEndEntityAt = 0x849E30;
constexpr uint8_t kEndEntityCode[] = {0x48, 0x8B, 0xC4, 0x55, 0x56, 0x48, 0x8D, 0xA8, 0x28, 0xFE,
                                      0xFF, 0xFF, 0x48, 0x81, 0xEC, 0xC8, 0x02, 0x00, 0x00, 0xF6,
                                      0x81, 0xE2, 0x00, 0x00, 0x00, 0x08};
constexpr uintptr_t kEntityFlags = 0xE2;  // bit 8: ended
using EndEntityFn = void (*)(uintptr_t entity);

using MemberPersonFn = uintptr_t (*)(uintptr_t roster, int32_t index);
using SetMatrixFn = void (*)(uintptr_t entity, const float* matrix);
using SetVectorFn = void (*)(uintptr_t entity, const float* vector);

using MaySpawnFn = bool (*)(uintptr_t manager, uint64_t kind);
using MakeMemberFn = uintptr_t* (*)(uintptr_t manager, uintptr_t* member, uintptr_t roster,
                                    uintptr_t entry, int32_t index);
using AddToListFn = void (*)(uintptr_t list, const uintptr_t* item);
using ReleaseFn = void (*)(uintptr_t object);

constexpr int kMostMembersRead = 64;
constexpr int kMostEntriesRead = 256;
constexpr uint64_t kLookMs = 250;
constexpr uint64_t kSummaryMs = 10000;
constexpr float kCensusCm = 20000.0f;  // the death feed: hostile people within 200 m of Jin
constexpr int kMostCensus = 400;  // war scale (2026-12-09)
constexpr int kMostCopies = 64;        // entries copied with another kind, kept for the run

std::atomic<uintptr_t> g_base{0};
std::atomic<bool> g_ready{false};
std::atomic<int> g_cap{48};
std::atomic<float> g_fps{50.0f};
std::atomic<bool> g_personOn{true};     // more_enemies.txt `person`
std::atomic<bool> g_personReady{false}; // the person code's bytes are as expected
std::atomic<bool> g_recordReady{false}; // the kind record lookup's bytes are as expected
std::atomic<bool> g_endReady{false};    // the entity end's bytes are as expected
std::atomic<bool> g_weakReady{false};   // the weak slot calls' bytes are as expected
uint64_t g_listOut = 0, g_nullsOut = 0, g_weakFaults = 0;  // under g_lock: taken out of our encounters
SafetyHookMid g_walkGuard;              // the second net (kWalkRosterAt)
std::atomic<uint64_t> g_walkNulls{0};   // null rosters the second net passed over
std::atomic<uint64_t> g_walkLineMs{0};  // its last line
SafetyHookMid g_waitGuard;              // the script waits' net (kWaitObjectAt)
std::atomic<uint64_t> g_waitNulls{0};   // gone ids it passed over
std::atomic<uint64_t> g_waitLineMs{0};  // its last line
SafetyHookMid g_rosterFreeGuard;        // crash 13 (kRosterFreeAt)
std::atomic<bool> g_slotsReady{false};  // the per-member array's resize and read are as expected
SafetyHookMid g_slotNet;                // crash 13's root, the net (kSlotNetAt)
SafetyHookMid g_saveNet;                // the save component's write (kSaveWriteAt)
std::atomic<uint64_t> g_slotsGrown{0};    // CallMake grew a roster's per-member array
std::atomic<uint64_t> g_slotNetHits{0}, g_slotNetFaults{0}, g_saveNetSkips{0};
std::atomic<uint64_t> g_slotNetLineMs{0}, g_saveNetLineMs{0};
// The save component's per-member arrays (SpawnSystem.h): the grows and the two byte nets.
std::atomic<bool> g_saveArraysReady{false};  // lookup, grow calls and layout as expected
SafetyHookMid g_stateNet, g_flagNet;         // kStateWriteAt, kFlagWriteAt
std::atomic<uint64_t> g_saveMakeGrows{0};    // CallMake grew a component's arrays
std::atomic<uint64_t> g_saveMakeNone{0};     // CallMake: no component, or not sized by the game yet
std::atomic<uint64_t> g_saveWriteGrows[3] = {};  // grown at a write: state, flag, save slot
std::atomic<uint64_t> g_saveWriteSkips[2] = {};  // skipped at a write: state, flag
std::atomic<uint64_t> g_saveGrowFaults{0};
std::atomic<uint64_t> g_saveGrowLineMs{0};
std::mutex g_slotNetLock;               // g_slotNetSeen (any thread; never held over a game call)
uintptr_t g_slotNetSeen[32] = {};       // rosters the net has logged (a ring)
int g_slotNetNext = 0;
std::mutex g_rescueLock;                // RescuedRosters (any thread; never held over a game call)
RescuedRosters g_rescued;               // under g_rescueLock
std::atomic<uint64_t> g_rescues{0}, g_rescuesLetGo{0}, g_rescueFull{0};
std::atomic<uint64_t> g_rescueLineMs{0};
MadePeople g_people;                    // under g_lock: the persons the mod made, until it ends them
RosterHolds g_holds;                    // under g_lock: rosters held while our persons are in their group
uint64_t g_holdsTaken = 0, g_holdsLet = 0, g_holdsFailed = 0, g_rosterEnds = 0;  // under g_lock
uint64_t g_endedWithRoster = 0, g_endedOutOfPlay = 0, g_endFaults = 0;  // under g_lock
bool g_wasCalm = false;                 // under g_lock
LineGate g_madeLines, g_endLines;       // under g_lock
uint64_t g_asked[static_cast<int>(Ask::Count)] = {};  // under g_lock: by what was asked
uint64_t g_unsound = 0;                 // under g_lock: persons retired unsound
SafetyHookMid g_directorGuard;          // the backstop (kDirectorRosterAt)
uint64_t g_lastRetireMs = 0;            // under g_lock: the last never-appeared retirement
Bans<64> g_kindBans, g_rosterBans;      // under g_lock: no person again for these
int g_personFaults = 0;                 // under g_lock: the person call faulted this often
Calm g_calm;                            // under g_lock: in play, Jin alive, for kCalmMs
BusyRosters g_busy;                     // under g_lock: rosters a member was just retired from
LeftMembers g_left;                     // under g_lock: members left in rosters (the cleanup)
uint64_t g_leftCleared = 0;             // under g_lock: of those, gone with their roster's end
uint64_t g_leftUnappeared = 0;          // under g_lock: never-appeared members forgotten, not defeated
std::atomic<uint64_t> g_nullRosters{0}; // null rosters the backstop passed over

std::recursive_mutex g_lock;
Registry g_registry;          // under g_lock

// Never in view (SpawnView.h, 2026-12-18). The rule and the headset's view (the game thread, each
// look), and what came of it (the minute line). Under g_lock.
spawnview::Rule g_viewRule;
float g_viewEye[3] = {};
float g_viewYaw = 0.0f;
uintptr_t g_viewIgnore = 0;
uint64_t g_viewAtMs = 0;
int g_raysThisLook = 0;
int g_rayRound = 0;                       // the donor the rays begin with, in turns
constexpr int kMostRaysPerLook = 4;       // rays at most each look (four looks a second)
constexpr int kMostJudgedPerLook = 24;    // members whose spots are judged at most each look (cheap: no game call)
constexpr int kMostDonorsTried = 6;       // living members of the roster whose spots are tried
constexpr uint64_t kViewFreshMs = 1000;   // a view older than this is not known
constexpr uint64_t kViewMinuteMs = 60000;
spawnview::Tally g_viewPlaced;            // the persons placed, by the verdict of their spot
uint64_t g_viewWaitLooks = 0, g_viewWaiters = 0, g_viewRays = 0, g_viewRaysBehind = 0, g_viewRanOut = 0;
uint64_t g_viewLastMinute = 0;
Inbox g_inbox[kCallers];      // under g_lock
Deaths g_deaths;              // under g_lock
Watch g_watch;                // under g_lock (the game thread)
Released g_releasedAllies;    // under g_lock
Tally g_tally;                // under g_lock
Budget g_budget;              // under g_lock
alignas(16) uint8_t g_copies[kMostCopies][horde::kEntryStride] = {};  // under g_lock
int g_nextCopy = 0;

// The game thread's own.
horde::FrameRate g_rate;
int32_t g_lastClock = 0;
LARGE_INTEGER g_lastFrame{};
uint64_t g_lastLook = 0, g_lastSummary = 0;
uint64_t g_lastMadeSum = 0;
std::atomic<uintptr_t> g_oniWaiting[kMostOniWaiting] = {};

// No C++ objects in the functions with __try.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
T Get(uintptr_t address, T fallback) {
    T value{};
    return Read(address, &value, sizeof(T)) ? value : fallback;
}

uintptr_t Base() { return g_base.load(std::memory_order_relaxed); }

uintptr_t VtableRva(uintptr_t object) {
    const uintptr_t base = Base();
    const uintptr_t vt = Get<uintptr_t>(object, 0);
    return vt > base && vt - base < 0x4000000 ? vt - base : 0;
}

bool IsPerson(uintptr_t object) {
    const uintptr_t vt = VtableRva(object);
    return vt == animal::kStepVtable || vt == animal::kStepSwapVtable;
}

bool CallMaySpawn(uintptr_t manager, uint64_t kind) {
    __try {
        return reinterpret_cast<MaySpawnFn>(Base() + horde::kMaySpawn)(manager, kind);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The roster's save component (0 if none), looked up as +0xB4A640 does.
uintptr_t CallSaveComponent(uintptr_t roster) {
    __try {
        const uintptr_t base = Base();
        const uintptr_t entity = *reinterpret_cast<const uintptr_t*>(roster + kRosterEntity);
        if (!entity) return 0;
        if (*reinterpret_cast<const uint8_t*>(entity + 4) !=
            *reinterpret_cast<const uint8_t*>(base + kSaveEntityKindAt))
            return 0;
        const uintptr_t context = reinterpret_cast<WorldContextFn>(base + kWorldContextAt)();
        return reinterpret_cast<FindComponentFn>(base + kFindComponentAt)(entity, kSaveComponentId, context);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// Grows the save component's two per-member arrays to `members` with the game's own grow calls,
// new entries as the game's sizing makes them (bytes 0; save slots {container, -1, -1}), and marks
// what grew dirty. Bit 1: the bytes grew, bit 2: the save slots grew; -1 if it faulted.
int CallGrowSaveArrays(uintptr_t comp, int32_t members) {
    __try {
        const uintptr_t base = Base();
        int grown = 0;
        int32_t* bytes = reinterpret_cast<int32_t*>(comp + kSaveByteCount);
        int32_t to = SaveArrayGrowTo(*bytes, members);
        if (to) {
            reinterpret_cast<GrowArrayFn>(base + kGrowBytesAt)(comp + kSaveBytes, to);
            if (*reinterpret_cast<const int32_t*>(comp + kSaveByteCapacity) >= to) {
                uint16_t* at = *reinterpret_cast<uint16_t**>(comp + kSaveBytes);
                for (int32_t i = *bytes; i < to; ++i) at[i] = 0;
                *bytes = to;
                grown |= 1;
            }
        }
        int32_t* slots = reinterpret_cast<int32_t*>(comp + kSaveSlotCount);
        to = SaveArrayGrowTo(*slots, members);
        if (to) {
            if (*reinterpret_cast<const int32_t*>(comp + kSaveSlotCapacity) < to) {
                reinterpret_cast<GrowArrayFn>(base + kGrowSlotsAt)(comp + kSaveSlots, SaveSlotsCapacity(to));
            }
            if (*reinterpret_cast<const int32_t*>(comp + kSaveSlotCapacity) >= to) {
                uint8_t* at = *reinterpret_cast<uint8_t**>(comp + kSaveSlots);
                for (int32_t i = *slots; i < to; ++i) {
                    uint8_t* e = at + static_cast<size_t>(i) * 16;
                    *reinterpret_cast<uintptr_t*>(e) = comp + kSaveContainer;
                    *reinterpret_cast<int32_t*>(e + 8) = -1;
                    *reinterpret_cast<int32_t*>(e + 12) = -1;
                }
                *slots = to;
                grown |= 2;
            }
        }
        if (grown) reinterpret_cast<DirtyFn>(base + kDirtyAt)(comp, grown);
        return grown;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// Each grow or skip of the save component's arrays: the first four, then one line in 10 s (the
// summary has the counts every 10 s).
void SaveArraysLine(const char* where, uintptr_t roster, uintptr_t comp, int32_t index, int32_t members,
                    int32_t bytesBefore, int32_t slotsBefore, int result, uint64_t n) {
    const uint64_t now = GetTickCount64();
    uint64_t last = g_saveGrowLineMs.load(std::memory_order_relaxed);
    if (!(n <= 4 || now - last >= 10000) || !g_saveGrowLineMs.compare_exchange_strong(last, now)) return;
    Log("spawn: the save component %p of roster %p (%d members, index %d) at %s: member bytes %d -> %d, "
        "save slots %d -> %d%s (%llu so far; thread %lu)",
        reinterpret_cast<void*>(comp), reinterpret_cast<void*>(roster), members, index, where, bytesBefore,
        Get<int32_t>(comp + kSaveByteCount, -1), slotsBefore, Get<int32_t>(comp + kSaveSlotCount, -1),
        result < 0 ? ", the grow FAULTED" : result == 0 ? ", NOT grown (write skipped)" : "",
        static_cast<unsigned long long>(n), GetCurrentThreadId());
}

// After a member of ours went into `roster`: its save component's arrays grow to the member count.
void GrowSaveAfterMake(uintptr_t roster) {
    if (!g_saveArraysReady.load(std::memory_order_relaxed)) return;
    const uintptr_t comp = CallSaveComponent(roster);
    const int32_t members = Get<int32_t>(roster + horde::kMemberCount, -1);
    const int32_t bytes = comp ? Get<int32_t>(comp + kSaveByteCount, -1) : -1;
    const int32_t slots = comp ? Get<int32_t>(comp + kSaveSlotCount, -1) : -1;
    if (!comp || (!SaveArrayGrowTo(bytes, members) && !SaveArrayGrowTo(slots, members))) {
        g_saveMakeNone.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const int r = CallGrowSaveArrays(comp, members);
    if (r < 0) g_saveGrowFaults.fetch_add(1, std::memory_order_relaxed);
    const uint64_t n = r > 0 ? g_saveMakeGrows.fetch_add(1, std::memory_order_relaxed) + 1
                             : g_saveMakeGrows.load(std::memory_order_relaxed);
    SaveArraysLine("a member of ours", roster, comp, members - 1, members, bytes, slots, r, n);
}

// At one of the game's writes into the arrays: an index past them grows them first. True if the
// index is inside the array (`countAt`) now; false: the write is to be skipped.
bool GrowSaveForWrite(const char* where, int which, uintptr_t roster, uintptr_t comp, uintptr_t countAt,
                      int32_t index) {
    const int32_t count = Get<int32_t>(comp + countAt, -1);
    if (index >= 0 && index < count) return true;
    const int32_t members = Get<int32_t>(roster + horde::kMemberCount, -1);
    const int32_t bytes = Get<int32_t>(comp + kSaveByteCount, -1);
    const int32_t slots = Get<int32_t>(comp + kSaveSlotCount, -1);
    int r = 0;
    if (g_saveArraysReady.load(std::memory_order_relaxed) && SaveArrayGrowForIndex(index, count, members)) {
        r = CallGrowSaveArrays(comp, members);
        if (r < 0) g_saveGrowFaults.fetch_add(1, std::memory_order_relaxed);
    }
    const int32_t now = Get<int32_t>(comp + countAt, -1);
    const bool in = index >= 0 && index < now;
    if (in) {
        const uint64_t n = g_saveWriteGrows[which].fetch_add(1, std::memory_order_relaxed) + 1;
        SaveArraysLine(where, roster, comp, index, members, bytes, slots, r, n);
    }
    return in;
}

// The state write's net (+0xB4DCBF, the game's thread).
void OnStateNet(SafetyHookContext& ctx) {
    const uintptr_t comp = static_cast<uintptr_t>(ctx.rsi);
    const int32_t index = static_cast<int32_t>(static_cast<uint64_t>(ctx.rbx) >> 1);
    if (GrowSaveForWrite("the state write (+0xB4DBF0)", 0, static_cast<uintptr_t>(ctx.rdi), comp,
                         kSaveByteCount, index))
        return;
    ctx.rip = Base() + kStateWriteSkipTo;
    const uint64_t n = g_saveWriteSkips[0].fetch_add(1, std::memory_order_relaxed) + 1;
    SaveArraysLine("the state write (+0xB4DBF0)", static_cast<uintptr_t>(ctx.rdi), comp, index,
                   Get<int32_t>(static_cast<uintptr_t>(ctx.rdi) + horde::kMemberCount, -1),
                   Get<int32_t>(comp + kSaveByteCount, -1), Get<int32_t>(comp + kSaveSlotCount, -1), 0, n);
}

// The flag write's net (+0xB4A6B4, the game's thread).
void OnFlagNet(SafetyHookContext& ctx) {
    const uintptr_t comp = static_cast<uintptr_t>(ctx.rax);
    const int32_t index = static_cast<int32_t>(ctx.rdx & 0xFFFFFFFFu);
    if (GrowSaveForWrite("the flag write (+0xB4A640)", 1, static_cast<uintptr_t>(ctx.rdi), comp,
                         kSaveByteCount, index))
        return;
    ctx.rip = Base() + kFlagWriteSkipTo;
    const uint64_t n = g_saveWriteSkips[1].fetch_add(1, std::memory_order_relaxed) + 1;
    SaveArraysLine("the flag write (+0xB4A640)", static_cast<uintptr_t>(ctx.rdi), comp, index,
                   Get<int32_t>(static_cast<uintptr_t>(ctx.rdi) + horde::kMemberCount, -1),
                   Get<int32_t>(comp + kSaveByteCount, -1), Get<int32_t>(comp + kSaveSlotCount, -1), 0, n);
}

// Makes a member of `roster` for `entry`, as the roster's start does, and puts it in the
// roster's list. 0 if it could not.
uintptr_t CallMake(uintptr_t manager, uintptr_t roster, uintptr_t entry, int32_t index) {
    __try {
        const uintptr_t base = Base();
        uintptr_t member = 0;
        reinterpret_cast<MakeMemberFn>(base + horde::kMakeMember)(manager, &member, roster, entry,
                                                                  index);
        if (!member) return 0;
        reinterpret_cast<AddToListFn>(base + horde::kAddToList)(roster + horde::kMembers, &member);
        // Crash 13's root: the roster's per-member array is sized only when a request links
        // (+0xB4C07F), so a member added after the start is past its end, and the person bind's
        // +0xB4C490 released what lies there. Grow it to the member count, the game's own way.
        const int32_t grow = SlotsGrowTo(*reinterpret_cast<const int32_t*>(roster + kRosterSlotCount),
                                         *reinterpret_cast<const int32_t*>(roster + horde::kMemberCount));
        if (grow) {
            reinterpret_cast<ResizeSlotsFn>(base + kResizeSlotsAt)(roster + kRosterSlots, grow);
            g_slotsGrown.fetch_add(1, std::memory_order_relaxed);
        }
        // The maker's own reference goes, as in the start; the roster's list keeps one.
        int32_t* refs = reinterpret_cast<int32_t*>(member + horde::kRefs);
        if (--*refs == 0) {
            reinterpret_cast<ReleaseFn>(base + horde::kRelease)(member);
            return 0;
        }
        return member;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool CallEndEntity(uintptr_t entity) {
    __try {
        if (*reinterpret_cast<const uint8_t*>(entity + kEntityFlags) & 8) return true;  // ended
        reinterpret_cast<EndEntityFn>(Base() + kEndEntityAt)(entity);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t CallKindRecord(uintptr_t manager, uint64_t kind) {
    __try {
        return reinterpret_cast<KindRecordFn>(Base() + kKindRecordAt)(manager, kind, 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// The roster's own "make member `index`'s person" (+0xB4BA50). 0: none made; `faulted` set if
// the call faulted.
uintptr_t CallMemberPerson(uintptr_t roster, int32_t index, bool* faulted) {
    *faulted = false;
    __try {
        return reinterpret_cast<MemberPersonFn>(Base() + kMemberPersonAt)(roster, index);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *faulted = true;
        return 0;
    }
}

// The warp's placing calls for a person: SetWorldMatrix, then no velocity and no spin when its
// vtable's slots are the entity's own setters (PlaceJinGame.cpp CallPlaceMount).
bool CallPlacePerson(uintptr_t person, const float* matrix) {
    alignas(16) const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    __try {
        const uintptr_t base = Base();
        const uintptr_t vtable = *reinterpret_cast<const uintptr_t*>(person);
        reinterpret_cast<SetMatrixFn>(base + kSetWorldMatrixAt)(person, matrix);
        if (*reinterpret_cast<const uintptr_t*>(vtable + kSlotVelocity) == base + kSetVelocityAt) {
            reinterpret_cast<SetVectorFn>(base + kSetVelocityAt)(person, zero);
        }
        if (*reinterpret_cast<const uintptr_t*>(vtable + kSlotSpin) == base + kSetSpinAt) {
            reinterpret_cast<SetVectorFn>(base + kSetSpinAt)(person, zero);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CodeMatches(uintptr_t offset, const uint8_t* bytes, size_t size) {
    uint8_t here[96] = {};
    if (size > sizeof(here) || !Read(Base() + offset, here, size)) return false;
    return std::memcmp(here, bytes, size) == 0;
}

int32_t IndexInRoster(uintptr_t roster, uintptr_t member) {
    const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
    const int32_t n = Get<int32_t>(roster + horde::kMemberCount, 0);
    for (int32_t i = n - 1; list && member && i >= 0 && i < 4096; --i) {  // ours is the last
        if (Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0) == member) return i;
    }
    return -1;
}

bool PersonAlive(uintptr_t who);
bool IsPerson(uintptr_t object);

// Whether `kind` is one of `roster`'s own entries' kinds (its data, [roster+0x28]: entries +0x50,
// count +0x58): the only kinds the game's own request makes people of.
// Also a kind of which the game itself made a member with a person in it: an Oni group's own roster
// (OniGroups.h) keeps its Mongol entries in its data, but its start made Oni members of them.
bool OwnKind(uintptr_t roster, uint64_t kind) {
    if (!kind) return false;
    const uintptr_t data = Get<uintptr_t>(roster + horde::kRosterData, 0);
    const uintptr_t entries = Get<uintptr_t>(data + horde::kEntries, 0);
    const int32_t n = Get<int32_t>(data + horde::kEntryCount, 0);
    for (int32_t i = 0; entries && i < n && i < kMostEntriesRead; ++i) {
        if (Get<uint64_t>(entries + static_cast<uintptr_t>(i) * horde::kEntryStride, 0) == kind) return true;
    }
    const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
    const int32_t count = Get<int32_t>(roster + horde::kMemberCount, 0);
    for (int32_t i = 0; list && i < count && i < kMostMembersRead; ++i) {
        const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
        if (!member || g_registry.Find(member)) continue;  // the game's own members only
        if (Get<uint64_t>(member + horde::kMemberKind, 0) != kind) continue;
        const uintptr_t who = Get<uintptr_t>(member + horde::kMemberPerson, 0);
        if (who && IsPerson(who)) return true;
    }
    return false;
}
bool RosterLive(uintptr_t roster) { return roster && VtableRva(roster) == horde::kRosterVtable; }

// One of an encounter's roster lists, read: every entry there and a roster.
bool ListClean(uintptr_t encounter, uintptr_t listAt, uintptr_t countAt) {
    const int32_t n = Get<int32_t>(encounter + countAt, -1);
    if (n < 0 || n > kMostEncounterRosters) return false;
    uintptr_t entries[kMostEncounterRosters] = {};
    const uintptr_t list = Get<uintptr_t>(encounter + listAt, 0);
    if (n > 0 && (!list || !Read(list, entries, sizeof(uintptr_t) * static_cast<size_t>(n)))) return false;
    return EncounterClean(entries, n, [](uintptr_t r) { return RosterLive(r); });
}

// Every roster of `roster`'s encounter is there (no encounter: nothing to walk).
bool EncounterOk(uintptr_t roster) {
    const uintptr_t encounter = Get<uintptr_t>(roster + kRosterEncounter, 0);
    if (!encounter) return true;
    return ListClean(encounter, kEncounterRosters, kEncounterRosterCount) &&
           ListClean(encounter, kEncounterReady, kEncounterReadyCount);
}

// A reference on a roster (the game's own count at +8), and its letting go: the last one goes
// through the game's release (+0x7E0560, the roster's vtable +0x10). SEH only.
bool CallHold(uintptr_t roster) {
    __try {
        int32_t* refs = reinterpret_cast<int32_t*>(roster + horde::kRefs);
        if (*refs <= 0) return false;  // already on its way out
        ++*refs;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallLetGo(uintptr_t roster, bool* last) {
    *last = false;
    __try {
        int32_t* refs = reinterpret_cast<int32_t*>(roster + horde::kRefs);
        if (--*refs == 0) {
            *last = true;
            reinterpret_cast<ReleaseFn>(Base() + horde::kRelease)(roster);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Whether `roster` is in one of `encounter`'s two lists.
bool Listed(uintptr_t encounter, uintptr_t roster) {
    const uintptr_t lists[2][2] = {{kEncounterRosters, kEncounterRosterCount},
                                   {kEncounterReady, kEncounterReadyCount}};
    for (const auto& l : lists) {
        const int32_t n = Get<int32_t>(encounter + l[1], 0);
        const uintptr_t list = Get<uintptr_t>(encounter + l[0], 0);
        for (int32_t i = 0; list && i < n && i < kMostEncounterRosters; ++i) {
            if (Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0) == roster) return true;
        }
    }
    return false;
}

// `roster` and every roster its encounter lists (both lists), at most `most`; 0 entries skipped.
int EncounterRosters(uintptr_t roster, uintptr_t* out, int most) {
    int n = 0;
    auto add = [&](uintptr_t r) {
        if (!r || n >= most || !RosterLive(r)) return;
        for (int i = 0; i < n; ++i) {
            if (out[i] == r) return;
        }
        out[n++] = r;
    };
    add(roster);
    const uintptr_t encounter = Get<uintptr_t>(roster + kRosterEncounter, 0);
    if (!encounter) return n;
    const uintptr_t lists[2][2] = {{kEncounterRosters, kEncounterRosterCount},
                                   {kEncounterReady, kEncounterReadyCount}};
    for (const auto& l : lists) {
        const int32_t c = Get<int32_t>(encounter + l[1], 0);
        const uintptr_t list = Get<uintptr_t>(encounter + l[0], 0);
        for (int32_t i = 0; list && i < c && i < kMostEncounterRosters; ++i) {
            add(Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0));
        }
    }
    return n;
}

// How many of `roster`'s encounter's rosters are not held yet.
int NewToHold(uintptr_t roster) {
    uintptr_t rs[kMostEncounterRosters + 1] = {};
    const int n = EncounterRosters(roster, rs, kMostEncounterRosters + 1);
    int k = 0;
    for (int i = 0; i < n; ++i) k += g_holds.Has(rs[i]) ? 0 : 1;
    return k;
}

// Holds `roster` and every roster of its encounter (crash 11, 18:27:06: a roster of an
// encounter with our persons died with no end the mod saw, and the director walked its null).
void HoldEncounterOf(uintptr_t roster) {
    uintptr_t rs[kMostEncounterRosters + 1] = {};
    const int n = EncounterRosters(roster, rs, kMostEncounterRosters + 1);
    for (int i = 0; i < n; ++i) {
        if (g_holds.Has(rs[i])) continue;
        if (g_holds.Room() && CallHold(rs[i]) && g_holds.Add(rs[i])) {
            ++g_holdsTaken;
        } else {
            ++g_holdsFailed;
        }
    }
}

// The held rosters let go once no member of ours is in them and their encounter no longer lists
// them (or is gone). Under g_lock, each look.
void LetGoHolds(uint64_t now) {
    // Rosters an encounter of ours listed since: held too.
    uintptr_t held[RosterHolds::kSize] = {};
    int h = 0;
    g_holds.ForEach([&](uintptr_t r) { held[h++] = r; });
    for (int i = 0; i < h; ++i) {
        if (Get<uintptr_t>(held[i] + kRosterEncounter, 0)) HoldEncounterOf(held[i]);
    }
    uintptr_t go[RosterHolds::kSize] = {};
    int n = 0;
    g_holds.ForEach([&](uintptr_t r) {
        bool oursIn = false;
        g_registry.ForEach([&](const Member& m) { oursIn = oursIn || m.roster == r; });
        const uintptr_t encounter = Get<uintptr_t>(r + kRosterEncounter, 0);
        // A person of ours still in its group keeps every roster of that group held.
        oursIn = oursIn || g_people.HasGroup(r, encounter);
        if (MayLetGo(oursIn, encounter && Listed(encounter, r))) go[n++] = r;
    });
    for (int i = 0; i < n; ++i) {
        bool last = false;
        const bool ok = CallLetGo(go[i], &last);
        g_holds.Remove(go[i]);
        ++g_holdsLet;
        if (g_endLines.Allow(now)) {
            Log("spawn: roster %p let go (no member of ours in it, no encounter lists it)%s",
                reinterpret_cast<void*>(go[i]),
                !ok ? ": the letting go FAULTED" : (last ? ": it was the last reference" : ""));
        }
    }
}

bool CallWeak(uintptr_t at, uintptr_t object, uintptr_t* slot) {
    __try {
        reinterpret_cast<WeakFn>(Base() + at)(object + 0x10, slot);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// A live counted object of the game (its magic, a count above 0): an encounter not freed.
bool ObjectLive(uintptr_t object) {
    return object && Get<uint32_t>(object + 0xC, 0) == kObjectMagic && Get<int32_t>(object + 8, 0) > 0;
}

// The encounter of one of our persons' rosters: the roster live (a roster's end takes its persons
// out of the table first, so it is not freed), its weak +0x250 (cleared when the encounter ends).
uintptr_t EncounterOfOurs(uintptr_t roster) {
    if (!IsRoster(roster)) return 0;
    const uintptr_t encounter = Get<uintptr_t>(roster + kRosterEncounter, 0);
    return ObjectLive(encounter) ? encounter : 0;
}

// Takes `roster` (0: every null) out of both of the encounter's lists, the game's way
// (WeakTakeOut). How many entries went. The game's thread, under g_lock.
int TakeOut(uintptr_t encounter, uintptr_t roster) {
    if (!g_weakReady.load(std::memory_order_relaxed) || !ObjectLive(encounter)) return 0;
    const uintptr_t lists[2][2] = {{kEncounterRosters, kEncounterRosterCount},
                                   {kEncounterReady, kEncounterReadyCount}};
    bool faulted = false;
    const auto unreg = [&](uintptr_t object, uintptr_t* slot) {
        faulted = !CallWeak(kWeakUnregAt, object, slot) || faulted;
    };
    const auto reg = [&](uintptr_t object, uintptr_t* slot) {
        faulted = !CallWeak(kWeakRegAt, object, slot) || faulted;
    };
    int out = 0;
    for (const auto& l : lists) {
        const int32_t n = Get<int32_t>(encounter + l[1], -1);
        const uintptr_t list = Get<uintptr_t>(encounter + l[0], 0);
        if (n <= 0 || n > kMostEncounterRosters || !list) continue;
        // Readable as a whole first: the writes below are the game's own, in place.
        uintptr_t probe[kMostEncounterRosters] = {};
        if (!Read(list, probe, sizeof(uintptr_t) * static_cast<size_t>(n))) continue;
        out += WeakTakeOut(reinterpret_cast<uintptr_t*>(list),
                           reinterpret_cast<int32_t*>(encounter + l[1]), roster, unreg, reg,
                           [&] { return !faulted; });
    }
    if (faulted) ++g_weakFaults;
    return out;
}

// The encounters our persons stand in (under g_lock).
int OurEncounterList(uintptr_t* out, int most) {
    return OurEncounters(g_people, [](uintptr_t r) { return EncounterOfOurs(r); }, out, most);
}

// Each look: any null still in an encounter of ours (a roster that ended with no end the mod saw)
// is taken out. Under g_lock, the game's thread.
void CompactOurEncounters(uint64_t now) {
    uintptr_t encs[MadePeople::kSize] = {};
    const int k = OurEncounterList(encs, MadePeople::kSize);
    for (int i = 0; i < k; ++i) {
        const int out = TakeOut(encs[i], 0);
        g_nullsOut += static_cast<uint64_t>(out);
        if (out && g_endLines.Allow(now)) {
            Log("spawn: encounter %p (persons of ours): %d null roster slot(s) taken out of its lists "
                "(a roster ended with no end seen)",
                reinterpret_cast<void*>(encs[i]), out);
        }
    }
}

// The second net at +0xA49D20 (the game's thread): a null roster is passed over, not read.
void OnWalkRoster(SafetyHookContext& ctx) {
    uintptr_t roster = 1;
    if (!Read(static_cast<uintptr_t>(ctx.rsi), &roster, sizeof(roster)) || roster) return;
    ctx.rip = Base() + kWalkNextAt;
    const uint64_t n = g_walkNulls.fetch_add(1, std::memory_order_relaxed) + 1;
    const uint64_t now = GetTickCount64();
    uint64_t last = g_walkLineMs.load(std::memory_order_relaxed);
    if ((n == 1 || now - last >= 10000) && g_walkLineMs.compare_exchange_strong(last, now)) {
        Log("spawn: the director's walk (+0xA49D20) passed over a NULL roster slot (director %p, slot "
            "%p; %llu so far): a roster left an encounter's list with no end the mod saw",
            reinterpret_cast<void*>(ctx.r13), reinterpret_cast<void*>(ctx.rsi),
            static_cast<unsigned long long>(n));
    }
}

// The script waits' net at +0x5759B0 (the game's thread): an id gone from the script VM's
// table is passed over, not read.
void OnWaitObject(SafetyHookContext& ctx) {
    uintptr_t object = 1;
    if (!Read(static_cast<uintptr_t>(ctx.rbx), &object, sizeof(object)) || object) return;
    ctx.rip = Base() + kWaitNextAt;
    const uint64_t n = g_waitNulls.fetch_add(1, std::memory_order_relaxed) + 1;
    const uint64_t now = GetTickCount64();
    uint64_t last = g_waitLineMs.load(std::memory_order_relaxed);
    if ((n == 1 || now - last >= 10000) && g_waitLineMs.compare_exchange_strong(last, now)) {
        Log("spawn: a script's wait (+0x5759B0, event handler +0x575780) passed over an id gone from "
            "the script VM's table (entry %p; %llu so far): it would have read [0+0x108] (crash "
            "16:43:54)",
            reinterpret_cast<void*>(ctx.rbx), static_cast<unsigned long long>(n));
    }
}

bool SetCount(uintptr_t object, int32_t count) {
    __try {
        *reinterpret_cast<volatile int32_t*>(object + 8) = count;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Crash 13: a roster destroyed at count 0 without ever being ended is kept (count back to 1, the
// destructor returns at once), and let go in Tick once the game has ended it. Any thread.
void OnRosterFreeHook(SafetyHookContext& ctx) {
    // Persons off (the shipped `person 0`): no work, the game's destructor runs as in the unmodded game.
    if (!g_personOn.load(std::memory_order_relaxed)) return;
    const uintptr_t roster = static_cast<uintptr_t>(ctx.rcx);
    const bool isRoster = VtableRva(roster) == horde::kRosterVtable;
    const uint8_t flags = Get<uint8_t>(roster + kEntityFlags, kEndedBit);
    const int32_t count = Get<int32_t>(roster + 8, -1);
    bool room = false, added = false;
    {
        std::lock_guard lock(g_rescueLock);
        room = g_rescued.Room() || g_rescued.Has(roster);
        if (OnRosterFree(isRoster, flags, count, room) == RosterFree::Rescue) {
            if (!SetCount(roster, 1)) return;  // not writable: the game's destructor runs
            added = g_rescued.Add(roster) || g_rescued.Has(roster);
        }
    }
    if (!added) {
        if (isRoster && !(flags & kEndedBit) && count == 0 && !room) g_rescueFull.fetch_add(1);
        return;
    }
    // Return at once with the roster (the destructor's own result): its body never runs.
    ctx.rax = roster;
    ctx.trampoline_rsp = ctx.rsp;
    const uint64_t n = g_rescues.fetch_add(1, std::memory_order_relaxed) + 1;
    const uint64_t now = GetTickCount64();
    uint64_t last = g_rescueLineMs.load(std::memory_order_relaxed);
    if ((n <= 4 || now - last >= 10000) && g_rescueLineMs.compare_exchange_strong(last, now)) {
        // Who let it go: the game's return addresses on the stack, nearest first.
        char callers[160] = {};
        size_t at = 0;
        int found = 0;
        for (int i = 0; i < 64 && found < 6; ++i) {
            const uintptr_t v = Get<uintptr_t>(static_cast<uintptr_t>(ctx.rsp) + static_cast<uintptr_t>(i) * 8, 0);
            if (v <= Base() || v - Base() >= 0x2000000) continue;
            const int w = std::snprintf(callers + at, sizeof(callers) - at, " +0x%llX",
                                        static_cast<unsigned long long>(v - Base()));
            if (w < 0 || static_cast<size_t>(w) >= sizeof(callers) - at) break;
            at += static_cast<size_t>(w);
            ++found;
        }
        Log("spawn: roster %p was being DESTROYED without ever being ended (flags %02X, encounter %p): "
            "kept until the game ends it (%llu so far; thread %lu; callers%s)",
            reinterpret_cast<void*>(roster), flags,
            reinterpret_cast<void*>(Get<uintptr_t>(roster + kRosterEncounter, 0)),
            static_cast<unsigned long long>(n), GetCurrentThreadId(), at ? callers : " none found");
    }
}

// The game's resize of a per-member array (`part` = roster+0xF0, the array at its +0x90).
bool CallResizeSlots(uintptr_t part, int32_t count) {
    __try {
        reinterpret_cast<ResizeSlotsFn>(Base() + kResizeSlotsAt)(part + 0x90, count);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// True the first time `roster` is seen by the net (a ring of the last 32).
bool SlotNetNew(uintptr_t roster) {
    std::lock_guard lock(g_slotNetLock);
    for (uintptr_t r : g_slotNetSeen) {
        if (r == roster) return false;
    }
    g_slotNetSeen[g_slotNetNext] = roster;
    g_slotNetNext = (g_slotNetNext + 1) % 32;
    return true;
}

// Up to `most` of the game's return addresses on the stack from `rsp`, nearest first.
void StackCallers(uintptr_t rsp, char* out, size_t size, int most) {
    size_t at = 0;
    int found = 0;
    out[0] = 0;
    for (int i = 0; i < 64 && found < most; ++i) {
        const uintptr_t v = Get<uintptr_t>(rsp + static_cast<uintptr_t>(i) * 8, 0);
        if (v <= Base() || v - Base() >= 0x2000000) continue;
        const int w = std::snprintf(out + at, size - at, " +0x%llX", static_cast<unsigned long long>(v - Base()));
        if (w < 0 || static_cast<size_t>(w) >= size - at) break;
        at += static_cast<size_t>(w);
        ++found;
    }
}

// Crash 13's net at +0xB4C490's entry (rcx = roster+0xF0, edx = index; any thread): an index past
// the roster's per-member array is grown into first, so the read stays in the roster's own array.
// With CallMake's growth in, this should never fire; if it does, something else adds members.
void OnSlotNet(SafetyHookContext& ctx) {
    const uintptr_t part = static_cast<uintptr_t>(ctx.rcx);
    const int32_t index = static_cast<int32_t>(ctx.rdx & 0xFFFFFFFFu);
    if (!Get<int32_t>(part + 0x10, 0)) return;  // the function returns before its read
    const int32_t slots = Get<int32_t>(part + 0x98, -1);
    const uintptr_t roster = Get<uintptr_t>(part, 0);
    const int32_t members = roster ? Get<int32_t>(roster + horde::kMemberCount, -1) : -1;
    const int32_t grow = SlotsGrowForIndex(index, slots, members);
    if (!grow) return;
    const bool ok = CallResizeSlots(part, grow);
    if (!ok) g_slotNetFaults.fetch_add(1, std::memory_order_relaxed);
    const uint64_t n = g_slotNetHits.fetch_add(1, std::memory_order_relaxed) + 1;
    const uint64_t now = GetTickCount64();
    uint64_t last = g_slotNetLineMs.load(std::memory_order_relaxed);
    if (!SlotNetNew(roster)) return;
    if ((n <= 4 || now - last >= 10000) && g_slotNetLineMs.compare_exchange_strong(last, now)) {
        char callers[160] = {};
        StackCallers(static_cast<uintptr_t>(ctx.rsp), callers, sizeof(callers), 6);
        Log("spawn: per-member slot index %d past the roster %p's array (%d, %d members): %s "
            "(crash 13's release; %llu so far; thread %lu; callers%s)",
            index, reinterpret_cast<void*>(roster), slots, members,
            ok ? "grown first" : "the resize FAULTED", static_cast<unsigned long long>(n),
            GetCurrentThreadId(), callers[0] ? callers : " none found");
    }
}

// The second out-of-bounds write (+0xB4D9A6, rbx = the save component, esi = index): skipped
// past the component's array.
void OnSaveNet(SafetyHookContext& ctx) {
    const uintptr_t comp = static_cast<uintptr_t>(ctx.rbx);
    const int32_t index = static_cast<int32_t>(ctx.rsi & 0xFFFFFFFFu);
    const int32_t count = Get<int32_t>(comp + kSaveSlotCount, -1);
    if (SaveSlotInRange(index, count)) return;
    // Past the save slots: grown first (r14 = the roster, +0xB4D937 `mov r14,rcx`), so the member's
    // team is recorded in its own slot; skipped only if they could not grow.
    if (GrowSaveForWrite("the save-slot write (+0xB4D920)", 2, static_cast<uintptr_t>(ctx.r14), comp,
                         kSaveSlotCount, index))
        return;
    ctx.rip = Base() + kSaveWriteSkipTo;
    const uint64_t n = g_saveNetSkips.fetch_add(1, std::memory_order_relaxed) + 1;
    const uint64_t now = GetTickCount64();
    uint64_t last = g_saveNetLineMs.load(std::memory_order_relaxed);
    if ((n <= 4 || now - last >= 10000) && g_saveNetLineMs.compare_exchange_strong(last, now)) {
        char callers[160] = {};
        StackCallers(static_cast<uintptr_t>(ctx.rsp), callers, sizeof(callers), 6);
        Log("spawn: a member's save-slot write (+0xCA3E50) for index %d past the component %p's array "
            "(%d) skipped (%llu so far; thread %lu; callers%s)",
            index, reinterpret_cast<void*>(comp), count, static_cast<unsigned long long>(n),
            GetCurrentThreadId(), callers[0] ? callers : " none found");
    }
}

// The rescued rosters the game has ended since: the mod's reference let go (the game's release;
// now ended, the destructor runs as usual). The game's thread, any state (the unload included).
void LetGoRescued() {
    uintptr_t go[RescuedRosters::kSize] = {};
    int n = 0;
    {
        std::lock_guard lock(g_rescueLock);
        n = g_rescued.TakeEnded(
            [](uintptr_t r) { return (Get<uint8_t>(r + kEntityFlags, 0) & kEndedBit) != 0; }, go,
            RescuedRosters::kSize);
    }
    for (int i = 0; i < n; ++i) {
        bool last = false;
        if (CallLetGo(go[i], &last)) g_rescuesLetGo.fetch_add(1, std::memory_order_relaxed);
    }
}

// The backstop at +0xA4B5F5 (the game's thread): a null roster is passed over, not read.
void OnDirectorRoster(SafetyHookContext& ctx) {
    if (!g_personOn.load(std::memory_order_relaxed)) return;
    uintptr_t roster = 1;
    if (!Read(static_cast<uintptr_t>(ctx.rsi), &roster, sizeof(roster)) || roster) return;
    ctx.rip = Base() + kDirectorNextAt;
    g_nullRosters.fetch_add(1, std::memory_order_relaxed);
}

// The living members of `roster` other than `member` (the donors), their places and world
// matrices, at most `most`. How many.
struct DonorAt {
    uintptr_t who = 0;
    float at[3] = {};
    float matrix[16] = {};
    bool matrixOk = false;
};
int Donors(uintptr_t roster, uintptr_t member, DonorAt* out, int most) {
    const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
    const int32_t n = Get<int32_t>(roster + horde::kMemberCount, 0);
    int found = 0;
    for (int i = 0; list && i < n && i < kMostMembersRead && found < most; ++i) {
        const uintptr_t other = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
        if (!other || other == member) continue;
        const uintptr_t who = Get<uintptr_t>(other + horde::kMemberPerson, 0);
        if (!who || !IsPerson(who) || !PersonAlive(who)) continue;
        DonorAt& d = out[found];
        if (!Read(who + horde::kPlace, d.at, sizeof(d.at)) || !PlaceOk(d.at)) continue;
        d.who = who;
        d.matrixOk = Read(who + kWorldMatrix, d.matrix, sizeof(d.matrix));
        ++found;
    }
    return found;
}

// Whether the world stands between the eyes and a spot's head height (SpawnView.h CoverOf): -1
// not cast (no filter, not the camera's thread, or this look's rays are spent), 0 clear, 1 between.
int WorldBetweenEyes(const float spot[3]) {
    if (!g_viewIgnore || g_raysThisLook >= kMostRaysPerLook || !groundray::CanCast()) return -1;
    ++g_raysThisLook;
    ++g_viewRays;
    const float to[3] = {spot[0], spot[1], spot[2] + spawnview::kHeadCm};
    float at[3] = {}, normal[3] = {};
    int surface = -1;
    const bool hit = groundray::CastSolid(g_viewEye, to, g_viewIgnore, groundray::kSolidFlag | groundray::kGroundFlags,
                                          at, normal, &surface);
    const int cover = spawnview::CoverOf(hit, at, to);
    if (cover == 1) ++g_viewRaysBehind;
    return cover;
}

// Where a member's person goes. Not one of those that must hide, the rule not used, or the view not
// known: beside the first donor as before (SpawnSystem.h PersonSpot). Else the first spot round any
// donor that is out of view, else (rays) one inside the view with the world between; none: false
// (the member waits). Under g_lock.
struct SpotChoice {
    float at[3] = {};
    const DonorAt* donor = nullptr;
    spawnview::Seen seen = spawnview::Seen::Off;
    float offDeg = NAN;  // from the gaze
    float eyeM = -1.0f;  // from the eyes, flat
    int inView = 0;      // spots tried that were in view
    float nearestDonorDeg = NAN, nearestDonorM = -1.0f;  // the donor nearest the gaze's middle
};
bool ChooseSpot(const Member& m, int k, const DonorAt* donors, int count, const float* jin, uint64_t now,
                SpotChoice* c) {
    const bool viewKnown = g_viewAtMs && now >= g_viewAtMs && now - g_viewAtMs < kViewFreshMs;
    const bool hide = MustHide(m.caller, m.faction) && g_viewRule.On();
    if (!hide || !viewKnown) {
        if (count <= 0 || !PersonSpot(donors[0].at, jin, k, c->at)) return false;
        c->donor = &donors[0];
        c->seen = !hide ? spawnview::Seen::Off : spawnview::Seen::NoView;
        if (viewKnown) {
            c->offDeg = spawnview::OffGazeDeg(c->at, g_viewEye, g_viewYaw);
            c->eyeM = spawnview::FlatM(c->at, g_viewEye);
        }
        return true;
    }
    float spots[spawnview::kMostCandidates][3];
    auto take = [&](const float at[3], int d, spawnview::Seen seen) {
        std::memcpy(c->at, at, sizeof(c->at));
        c->donor = &donors[d];
        c->seen = seen;
        c->offDeg = spawnview::OffGazeDeg(at, g_viewEye, g_viewYaw);
        c->eyeM = spawnview::FlatM(at, g_viewEye);
        return true;
    };
    // Out of the view by the angle alone: any spot round any donor.
    for (int d = 0; d < count; ++d) {
        const float off = spawnview::OffGazeDeg(donors[d].at, g_viewEye, g_viewYaw);
        if (std::isfinite(off) && (!std::isfinite(c->nearestDonorDeg) || off < c->nearestDonorDeg)) {
            c->nearestDonorDeg = off;
            c->nearestDonorM = spawnview::FlatM(donors[d].at, g_viewEye);
        }
        const int n = spawnview::Candidates(donors[d].at, jin, k, spots, spawnview::kMostCandidates);
        for (int i = 0; i < n; ++i) {
            if (!PlaceOk(spots[i])) continue;
            const spawnview::Seen seen = spawnview::Judge(spots[i], true, g_viewEye, g_viewYaw, g_viewRule);
            if (seen == spawnview::Seen::InView) ++c->inView;
            if (spawnview::Hidden(seen)) return take(spots[i], d, seen);
        }
    }
    // Inside the view, the world between: one ray a donor (its far side from Jin, the first spot),
    // the donors in turns from look to look, at most kMostRaysPerLook a look for all members.
    if (!g_viewRule.los) return false;
    const int first = count > 0 ? (g_rayRound++ % count) : 0;
    for (int j = 0; j < count; ++j) {
        const int d = (first + j) % count;
        if (spawnview::Candidates(donors[d].at, jin, k, spots, 1) != 1 || !PlaceOk(spots[0])) continue;
        spawnview::Seen seen = spawnview::Judge(spots[0], true, g_viewEye, g_viewYaw, g_viewRule);
        if (!spawnview::WantsRay(seen, g_viewRule)) continue;
        const int los = WorldBetweenEyes(spots[0]);
        if (los < 0) return false;  // no ray now: the next look
        seen = spawnview::Judge(spots[0], true, g_viewEye, g_viewYaw, g_viewRule, los);
        if (spawnview::Hidden(seen)) return take(spots[0], d, seen);
    }
    return false;
}

// The member's person, asked of the game and placed beside a living member of its roster
// (docs/SPAWN-NEVER-APPEARS.md), out of the onryō's view (SpawnView.h). Under g_lock, right after
// the member was made and kept, and at the next looks while it waits. False when it waits for a
// spot out of view (not counted as a person asked this look).
bool AskPerson(Member& m, int k) {
    const uint64_t now = GetTickCount64();
    auto done = [&](Ask a) { m.ask = a; ++g_asked[static_cast<int>(a)]; };
    if (!g_personOn.load(std::memory_order_relaxed)) return done(Ask::Off), true;
    if (!g_personReady.load(std::memory_order_relaxed)) return done(Ask::NotReady), true;
    DonorAt donors[kMostDonorsTried];
    const int donorCount = Donors(m.roster, m.member, donors, kMostDonorsTried);
    if (donorCount <= 0) {
        done(Ask::NoDonor);
        if (g_madeLines.Allow(now)) {
            Log("spawn: member %p (%s, roster %p): %s", reinterpret_cast<void*>(m.member),
                CallerName(m.caller), reinterpret_cast<void*>(m.roster), AskName(m.ask));
        }
        return true;
    }
    const int32_t index = IndexInRoster(m.roster, m.member);
    if (index < 0) return done(Ask::NoIndex), true;
    // Only what the game's own request would make (crash 5): the roster's own kind, a loaded
    // character, nothing that failed before.
    const uint64_t kind = Get<uint64_t>(m.member + horde::kMemberKind, 0);
    const Ask allowed = PersonAllowed(OwnKind(m.roster, kind), g_kindBans.Has(kind),
                                      g_rosterBans.Has(m.roster), g_personFaults);
    if (allowed != Ask::NotAsked) {
        done(allowed);
        if (g_madeLines.Allow(now)) {
            Log("spawn: member %p (%s, roster %p, kind %llX): %s", reinterpret_cast<void*>(m.member),
                CallerName(m.caller), reinterpret_cast<void*>(m.roster),
                static_cast<unsigned long long>(kind), AskName(m.ask));
        }
        return true;
    }
    const bool whole = EncounterOk(m.roster);
    if (!whole) {
        m.cleanSinceMs = 0;
    } else if (!m.cleanSinceMs) {
        m.cleanSinceMs = now;
    }
    if (!whole || !StableFor(m.cleanSinceMs, now)) {
        // Not counted each look: once a member, the first time it waits.
        if (m.ask != Ask::EncounterWait) {
            done(Ask::EncounterWait);
            if (g_madeLines.Allow(now)) {
                Log("spawn: member %p (%s, roster %p): its encounter %p %s; its person waits (asked "
                    "again at the next looks)",
                    reinterpret_cast<void*>(m.member), CallerName(m.caller),
                    reinterpret_cast<void*>(m.roster),
                    reinterpret_cast<void*>(Get<uintptr_t>(m.roster + kRosterEncounter, 0)),
                    whole ? "is whole, not yet for 3 s" : "has a roster not loaded");
            }
        }
        return true;
    }
    {
        const uintptr_t manager = Get<uintptr_t>(Base() + horde::kSpawnManager, 0);
        const uintptr_t record = manager && g_recordReady.load() ? CallKindRecord(manager, kind) : 0;
        const uintptr_t at = Get<int32_t>(m.member + 0x68, -1) == 1 ? 0x10 : 0x8;
        if (!record || !Get<uintptr_t>(record + at, 0)) {
            done(Ask::NoTemplate);
            g_kindBans.Add(kind);
            if (g_madeLines.Allow(now)) {
                Log("spawn: member %p (%s, roster %p, kind %llX): %s (record %p)",
                    reinterpret_cast<void*>(m.member), CallerName(m.caller),
                    reinterpret_cast<void*>(m.roster), static_cast<unsigned long long>(kind),
                    AskName(m.ask), reinterpret_cast<void*>(record));
            }
            return true;
        }
    }
    float jin[3] = {};
    const uintptr_t hero = Get<uintptr_t>(Base() + horde::kLocalHero, 0);
    const bool jinOk = hero && Read(hero + horde::kPlace, jin, sizeof(jin)) && PlaceOk(jin);
    // Never in view (SpawnView.h): the spot is chosen before the game makes the person; none out
    // of view: no person now, asked again at the next looks (its time to appear waits too, at most
    // kMostWaitMs more).
    SpotChoice choice;
    if (!ChooseSpot(m, k, donors, donorCount, jinOk ? jin : nullptr, now, &choice)) {
        m.viewWaitMs += spawnview::WaitStep(m.viewLookMs, now);
        m.viewLookMs = now;
        ++g_viewWaitLooks;
        if (m.ask != Ask::ViewWait) {
            done(Ask::ViewWait);
            ++g_viewWaiters;
            if (g_madeLines.Allow(now)) {
                Log("spawn: member %p (%s, roster %p) waits for a spot out of view: %d living member(s) of its "
                    "group, %d spot(s) round them in view (the nearest to the gaze's middle %.0f deg from it, "
                    "%.0f m); the view %.0f deg each side%s; asked again at the next looks (at most %.0f s)",
                    reinterpret_cast<void*>(m.member), CallerName(m.caller), reinterpret_cast<void*>(m.roster),
                    donorCount, choice.inView,
                    std::isfinite(choice.nearestDonorDeg) ? static_cast<double>(choice.nearestDonorDeg) : -1.0,
                    static_cast<double>(choice.nearestDonorM), static_cast<double>(g_viewRule.halfDeg),
                    g_viewRule.los ? (g_viewIgnore ? ", rays for the world between" : ", no ray filter yet")
                                   : ", no rays (view_los off)",
                    static_cast<double>(spawnview::kMostWaitMs) / 1000.0);
            }
        }
        return false;
    }
    m.viewLookMs = 0;
    g_viewPlaced.Note(choice.seen);
    bool faulted = false;
    const uintptr_t person = CallMemberPerson(m.roster, index, &faulted);
    if (faulted || !person) {
        done(faulted ? Ask::Faulted : Ask::NoPerson);
        // Never again for this kind or this roster; two faults turn persons off for the run.
        g_kindBans.Add(kind);
        g_rosterBans.Add(m.roster);
        if (faulted && ++g_personFaults >= kMostPersonFaults) {
            Log("spawn: the person call faulted %d times: persons OFF for this run", g_personFaults);
        }
        if (g_madeLines.Allow(now)) {
            Log("spawn: member %p (%s, roster %p, index %d): %s", reinterpret_cast<void*>(m.member),
                CallerName(m.caller), reinterpret_cast<void*>(m.roster), index, AskName(m.ask));
        }
        return true;
    }
    done(Ask::Made);
    m.madePerson = person;
    // No hold (crash 12): a roster's end clears its weak slots whatever its count, so a reference
    // never kept a slot; the encounter lists are kept null-free instead (TakeOut).
    // Ended with its group (any roster of its encounter ending), or when calm play stops.
    g_people.Add(person, m.roster, Get<uintptr_t>(m.roster + kRosterEncounter, 0));
    float gameAt[3] = {};
    const bool gameAtOk = Read(person + horde::kPlace, gameAt, sizeof(gameAt));
    if (IsPerson(person)) {
        float matrix[16] = {};
        PersonMatrix(choice.donor->matrixOk ? choice.donor->matrix : nullptr, choice.at, matrix);
        m.placed = CallPlacePerson(person, matrix);
    }
    if (g_madeLines.Allow(now)) {
        const float dx = choice.at[0] - jin[0], dy = choice.at[1] - jin[1];
        Log("spawn: the game made person %p for member %p (%s, roster %p, index %d) at (%.0f %.0f "
            "%.0f); %s (%.0f %.0f %.0f) beside person %p, %.1f m from Jin; %.0f deg from the gaze, %.1f m from "
            "the eyes (%s)",
            reinterpret_cast<void*>(person), reinterpret_cast<void*>(m.member), CallerName(m.caller),
            reinterpret_cast<void*>(m.roster), index, gameAtOk ? static_cast<double>(gameAt[0]) : 0.0,
            gameAtOk ? static_cast<double>(gameAt[1]) : 0.0,
            gameAtOk ? static_cast<double>(gameAt[2]) : 0.0,
            m.placed ? "placed at" : "NOT placed (not a person, or the call faulted); meant for",
            static_cast<double>(choice.at[0]), static_cast<double>(choice.at[1]), static_cast<double>(choice.at[2]),
            reinterpret_cast<void*>(choice.donor->who),
            jinOk ? std::sqrt(static_cast<double>(dx * dx + dy * dy)) / 100.0 : -1.0,
            std::isfinite(choice.offDeg) ? static_cast<double>(choice.offDeg) : -1.0,
            static_cast<double>(choice.eyeM), spawnview::SeenName(choice.seen));
    }
    return true;
}

bool InRosterList(uintptr_t roster, uintptr_t member) {
    const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
    const int32_t n = Get<int32_t>(roster + horde::kMemberCount, 0);
    for (int i = 0; list && member && i < n && i < 4096; ++i) {
        if (Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0) == member) return true;
    }
    return false;
}

// A member's fields that say how far its spawning came (the constructor +0x945020 sets them;
// +0x946490 sets the person and drops +0x98), for the log.
void MemberFields(uintptr_t member, char* out, size_t size) {
    std::snprintf(out, size,
                  "state %d, +0x78 %d, +0x88 %d, +0x90 %llX, +0x98 %llX, +0xA0 %u, +0xA1 %u, "
                  "+0xC4 %u, +0xC7 %u, +0xC8 %d",
                  Get<int32_t>(member + horde::kMemberState, -99), Get<int32_t>(member + 0x78, -99),
                  Get<int32_t>(member + 0x88, -99),
                  static_cast<unsigned long long>(Get<uint64_t>(member + 0x90, 0)),
                  static_cast<unsigned long long>(Get<uintptr_t>(member + 0x98, 0)),
                  Get<uint8_t>(member + 0xA0, 0xFF), Get<uint8_t>(member + 0xA1, 0xFF),
                  Get<uint8_t>(member + 0xC4, 0xFF), Get<uint8_t>(member + 0xC7, 0xFF),
                  Get<int32_t>(member + 0xC8, -99));
}

// Why a member of ours had no person after kAppearMs, as far as the game's fields tell: its
// own fields beside those of a member of the same roster that did appear, the roster's
// encounter (+0x250) and its mode (+0x708: 2 lets the AI take members with no person), and
// whether the spawn manager may spawn its kind now.
void LogWhyUnspawned(const char* who, uintptr_t roster, uintptr_t member) {
    char mine[200] = {}, theirs[200] = "none of its members has a person";
    MemberFields(member, mine, sizeof(mine));
    const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
    const int32_t n = Get<int32_t>(roster + horde::kMemberCount, 0);
    for (int i = 0; list && i < n && i < kMostMembersRead; ++i) {
        const uintptr_t other = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
        if (other && other != member && Get<uintptr_t>(other + horde::kMemberPerson, 0)) {
            MemberFields(other, theirs, sizeof(theirs));
            break;
        }
    }
    const uintptr_t encounter = Get<uintptr_t>(roster + 0x250, 0);
    const uintptr_t manager = Get<uintptr_t>(Base() + horde::kSpawnManager, 0);
    const uint64_t kind = Get<uint64_t>(member + horde::kMemberKind, 0);
    Log("%s: why member %p never appeared: its fields: %s; a member that appeared: %s; roster "
        "task word %u, %d members, encounter %p (mode %d); the spawn manager may spawn its kind "
        "%llX now: %s",
        who, reinterpret_cast<void*>(member), mine, theirs,
        static_cast<unsigned>(Get<uint16_t>(roster + 0xD8, 0xFFFF)), n,
        reinterpret_cast<void*>(encounter), encounter ? Get<int32_t>(encounter + 0x708, -99) : -99,
        static_cast<unsigned long long>(kind),
        manager && kind ? (CallMaySpawn(manager, kind) ? "yes" : "NO") : "unknown");
}

// The one way the mod lets a member of its own go (every caller: the never-appeared, a clone sent
// away, the spirit dog, the yard): forgotten and left in its roster as it is. NEVER the game's
// defeat (+0x9455A0, or the state setter +0xB4AB10 with state 3): the defeat of a roster's last
// undefeated member ends and deletes the roster while an encounter that our people keep going
// still lists it (crashes 1 to 7, docs/SPAWN-NEVER-APPEARS.md). `who` (or null) asks for the
// fields line; the "left" line is gated by the caller. Returns what was done.
const char* LeaveMember(const char* who, uintptr_t roster, uintptr_t member) {
    tsv::heapwatch::Event("spawn: a member left in its roster");
    if (!IsRoster(roster)) return "its roster went (left to the game)";
    const bool listed = InRosterList(roster, member);
    if (listed && who) LogWhyUnspawned(who, roster, member);
    Log("spawn: member %p left in roster %p (never defeated through the game)",
        reinterpret_cast<void*>(member), reinterpret_cast<void*>(roster));
    if (listed) g_left.Add(member, roster);  // cleared when the game ends the roster
    return listed ? "left in its roster as it is (never defeated through the game)"
                  : "NOT found in its roster (left to the game)";
}

bool PersonAlive(uintptr_t who) {
    return Get<int32_t>(who + horde::kLife, -1) == 0 && Get<float>(who + horde::kHealth, 0.0f) > 0.0f;
}

// What is read of a member now (under g_lock).
Look LookAt(const Member& m) {
    Look l;
    l.rosterLive = IsRoster(m.roster);
    if (!l.rosterLive) return l;
    const uintptr_t who = Get<uintptr_t>(m.member + horde::kMemberPerson, 0);
    // A bear of a wildlife group (MoreEnemies.h groups::WildFighter) is a CHorse, a CStep
    // underneath (place, life and health the same fields): without this a copied bear that
    // appeared would be taken for one that never did, and retired.
    const bool beast = who && VtableRva(who) == animal::kHorseVtable &&
                       animal::IsAnimal(Get<int32_t>(who + horde::kArchetype, -1)) &&
                       Get<int32_t>(who + horde::kArchetype, -1) != animal::kHorse;
    if (who && (IsPerson(who) || beast)) {
        l.person = who;
        l.alive = PersonAlive(who);
        l.atKnown = Read(who + horde::kPlace, l.at, sizeof(l.at)) && std::isfinite(l.at[0]);
        // Sound: bound to this member, and its encounter's rosters all there (the crash of
        // 14:49: the director walks them with no null test).
        l.sound = Get<uintptr_t>(who + kPersonMember, 0) == m.member && EncounterOk(m.roster);
    }
    return l;
}

Note NoteOf(Event e, const Member& m, uint64_t now) {
    Note n;
    n.event = e;
    n.member = m.member;
    n.roster = m.roster;
    n.person = m.person;
    n.group = m.group;
    n.faction = m.faction;
    n.madeMs = m.madeMs;
    n.ms = now;
    std::memcpy(n.at, m.at, sizeof(n.at));
    return n;
}

// The persons of the members made since the last look, at most kMostPersonsPerLook (each makes
// a character in the game: paced as the retirements are, bout 267). Under g_lock.
void AskPersons() {
    int asked = 0, judged = 0;
    g_raysThisLook = 0;
    g_registry.ForEach([&](Member& m) {
        if (!WantsPerson(m.ask) || m.life != Life::Waiting || !MayAskPerson(asked) || judged >= kMostJudgedPerLook) {
            return;
        }
        ++judged;
        // Its number among ours in this roster spreads the people around their donor.
        int k = 0;
        g_registry.ForEach([&](const Member& o) {
            k += o.roster == m.roster && o.member != m.member && !WantsPerson(o.ask) ? 1 : 0;
        });
        // One waiting for a spot out of view is not a person asked of the game.
        if (AskPerson(m, k)) ++asked;
    });
}

// Never in view's minute line (SpawnView.h): what the persons' spots were, how long members waited.
void ViewMinute(uint64_t now) {
    if (now - g_viewLastMinute < kViewMinuteMs) return;
    g_viewLastMinute = now;
    uint64_t placed = 0;
    for (int i = 0; i < spawnview::kSeens; ++i) placed += g_viewPlaced.seen[i];
    if (!placed && !g_viewWaitLooks && !g_viewRanOut) return;
    int waiting = 0;
    g_registry.ForEach([&](const Member& m) { waiting += m.member && m.ask == Ask::ViewWait ? 1 : 0; });
    using spawnview::Seen;
    Log("spawn: never in view (the view %.0f deg each side%s, never nearer than %.0f m): in the last minute %llu "
        "person(s) placed: %llu out of view, %llu behind the world, %llu with the gaze not known, %llu allies or the "
        "yard (they appear where asked); %llu member(s) began to wait for a spot out of view (%llu looks), %d waiting "
        "now, %llu ran out of their wait (left as never appeared); %llu ray(s), %llu met the world",
        static_cast<double>(g_viewRule.halfDeg), g_viewRule.los ? ", the world between counts" : "",
        static_cast<double>(g_viewRule.nearestM), static_cast<unsigned long long>(placed),
        static_cast<unsigned long long>(g_viewPlaced.Of(Seen::OutOfView)),
        static_cast<unsigned long long>(g_viewPlaced.Of(Seen::Behind)),
        static_cast<unsigned long long>(g_viewPlaced.Of(Seen::NoView)),
        static_cast<unsigned long long>(g_viewPlaced.Of(Seen::Off)), static_cast<unsigned long long>(g_viewWaiters),
        static_cast<unsigned long long>(g_viewWaitLooks), waiting, static_cast<unsigned long long>(g_viewRanOut),
        static_cast<unsigned long long>(g_viewRays), static_cast<unsigned long long>(g_viewRaysBehind));
    g_viewPlaced = spawnview::Tally{};
    g_viewWaiters = g_viewWaitLooks = g_viewRanOut = g_viewRays = g_viewRaysBehind = 0;
}

// Every member's step: appeared, died, retired, its roster gone. Under g_lock.
void StepMembers(uint64_t now, bool calm) {
    int retired = 0;
    g_registry.ForEach([&](Member& m) {
        const Event e = Step(m, LookAt(m), now);
        if (e == Event::None) return;
        // Not in play or Jin down: a never-appeared member waits (no defeat now).
        if (e == Event::NeverAppeared && !calm) return;
        if (e == Event::NeverAppeared && m.ask == Ask::ViewWait) ++g_viewRanOut;
        // One of a held roster (an encounter with our people): forgotten, never defeated.
        if (e == Event::NeverAppeared && !DefeatUnappeared(false)) {
            ++g_tally.never[static_cast<int>(m.caller)];
            ++g_leftUnappeared;
            g_busy.Add(m.roster, now);
            g_inbox[static_cast<int>(m.caller)].Push(NoteOf(e, m, now));
            if (g_endLines.Allow(now)) {
                Log("spawn: a %s member %p (roster %p) did not appear in %.0f s (%s): %s",
                    CallerName(m.caller), reinterpret_cast<void*>(m.member),
                    reinterpret_cast<void*>(m.roster), static_cast<double>(kAppearMs) / 1000.0,
                    NeverReason(m), LeaveMember(nullptr, m.roster, m.member));
            }
            m = Member{};
            return;
        }
        if (e == Event::Unsound) {
            // Told once and kept: never the game's defeat while its encounter is half loaded
            // (16:00:54, 16:02:18: seven defeats at once, the crash 105 ms later).
            ++g_unsound;
            if (g_endLines.Allow(now)) {
                const uintptr_t who = Get<uintptr_t>(m.member + horde::kMemberPerson, 0);
                Log("spawn: a %s member %p (person %p) is unsound: %s; kept as it is (no defeat)",
                    CallerName(m.caller), reinterpret_cast<void*>(m.member), reinterpret_cast<void*>(who),
                    Get<uintptr_t>(who + kPersonMember, 0) != m.member
                        ? "the person is not bound to it"
                        : (EncounterOk(m.roster) ? "its encounter's rosters all there now"
                                                 : "its encounter has a roster not loaded"));
            }
            return;
        }
        // Never the game's defeat while its encounter is half loaded: it waits, and after
        // kLeaveMs it is left to the game as it is (forgotten, not defeated).
        if (e == Event::NeverAppeared && !EncounterOk(m.roster)) {
            if (!LeaveUnretired(m.madeMs, now)) return;
            ++g_tally.never[static_cast<int>(m.caller)];
            if (g_endLines.Allow(now)) {
                LeaveMember(nullptr, m.roster, m.member);
                Log("spawn: a %s member %p (roster %p) never appeared; its encounter has a roster not "
                    "loaded, so it is left to the game as it is (not defeated)",
                    CallerName(m.caller), reinterpret_cast<void*>(m.member),
                    reinterpret_cast<void*>(m.roster));
            }
            m = Member{};
            return;
        }
        // Retirements spread over the looks (MayRetire): this one waits for the next look.
        if (e == Event::NeverAppeared &&
            (!MayRetire(retired) || !RetireDue(g_lastRetireMs, now))) {
            return;  // the next looks (one a second at most)
        }
        if (e == Event::NeverAppeared) {
            ++retired;
            g_lastRetireMs = now;
            g_busy.Add(m.roster, now);
        }
        const int c = static_cast<int>(m.caller);
        g_inbox[c].Push(NoteOf(e, m, now));
        if (e == Event::Appeared) {
            ++g_tally.appeared[c];
            if (g_endLines.Allow(now)) {
                Log("spawn: member %p (%s) appeared: person %p%s, %llu ms after it was made",
                    reinterpret_cast<void*>(m.member), CallerName(m.caller),
                    reinterpret_cast<void*>(m.person),
                    m.madePerson && m.madePerson != m.person ? " (not the one the mod asked for)" : "",
                    static_cast<unsigned long long>(now >= m.madeMs ? now - m.madeMs : 0));
            }
            return;
        }
        if (e == Event::Died && !Hostile(m.faction)) {
            ++g_tally.died[c];
            ++g_tally.diedBy[static_cast<int>(m.faction)];
            g_releasedAllies.Add(m.person);
            g_watch.Drop(m.person);
            Log("spawn: a %s member (%s) is down: not in the death feed (Jin's side)",
                CallerName(m.caller), FactionName(m.faction));
        } else if (e == Event::Died) {
            ++g_tally.died[c];
            ++g_tally.diedBy[static_cast<int>(m.faction)];
            Death d;
            d.person = m.person;
            d.faction = m.faction;
            d.archetype = m.person ? Get<int32_t>(m.person + horde::kArchetype, -1) : -1;
            d.ours = true;
            d.caller = m.caller;
            d.ms = now;
            std::memcpy(d.at, m.at, sizeof(d.at));
            g_deaths.Push(d);
            g_watch.Drop(m.person);
        } else if (e == Event::NeverAppeared) {
            ++g_tally.never[c];
            const bool line = g_endLines.Allow(now);
            const char* done = line ? LeaveMember(CallerName(m.caller), m.roster, m.member) : "left";
            if (line) {
                Log("spawn: a %s member %p (%s, roster %p) did not appear in %.0f s (%s): %s",
                    CallerName(m.caller), reinterpret_cast<void*>(m.member), FactionName(m.faction),
                    reinterpret_cast<void*>(m.roster), static_cast<double>(kAppearMs) / 1000.0,
                    NeverReason(m), done);
            }
        }
        m = Member{};
    });
}

// One of the mod's allies, now or released. Under g_lock.
bool AllyLocked(uintptr_t person) {
    if (!person) return false;
    if (g_releasedAllies.Has(person)) return true;
    const Member* m = g_registry.FindPerson(person);
    return m && !Hostile(m->faction);
}

// The hostile people near Jin: those seen alive are watched; one watched and not seen now is a
// death if his person is still a person and not alive. Under g_lock.
void Census(uint64_t now) {
    static debugtools::NearFoe foes[kMostCensus];  // large: not on the game's stack
    static Watched missing[Watch::kSize];
    const int n = debugtools::AllFoesNear(foes, kMostCensus, kCensusCm, nullptr);
    for (int i = 0; i < n; ++i) {
        float at[3] = {};
        if (AllyLocked(foes[i].who)) continue;  // Jin's side (Ghost Host's clones): not watched
        if (!Read(foes[i].who + horde::kPlace, at, sizeof(at))) continue;
        g_watch.Seen(foes[i].who, foes[i].archetype, at, now);
    }
    const int m = g_watch.Missing(now, missing, Watch::kSize);
    for (int i = 0; i < m; ++i) {
        const Watched& w = missing[i];
        if (!IsPerson(w.person)) {
            g_watch.Drop(w.person);  // freed (unloaded): not a death anyone saw
            continue;
        }
        if (PersonAlive(w.person)) continue;  // out of range only
        Death d;
        d.person = w.person;
        d.archetype = Get<int32_t>(w.person + horde::kArchetype, w.archetype);
        const Member* ours = g_registry.FindPerson(w.person);
        d.ours = ours != nullptr;
        d.caller = ours ? ours->caller : Caller::Groups;
        d.faction = ours ? ours->faction : FactionOfArchetype(d.archetype);
        d.ms = now;
        if (!Read(w.person + horde::kPlace, d.at, sizeof(d.at))) std::memcpy(d.at, w.at, sizeof(d.at));
        g_deaths.Push(d);
        if (!ours) ++g_tally.diedBy[static_cast<int>(d.faction)];
        g_watch.Drop(w.person);
    }
}

// The Oni members waiting to appear, for the flavor hook (any thread).
void PublishOniWaiting() {
    int k = 0;
    g_registry.ForEach([&](const Member& m) {
        if (k < kMostOniWaiting && m.faction == Faction::Oni && m.life == Life::Waiting) {
            g_oniWaiting[k++].store(m.member, std::memory_order_relaxed);
        }
    });
    for (; k < kMostOniWaiting; ++k) g_oniWaiting[k].store(0, std::memory_order_relaxed);
}

void Summary(uint64_t now) {
    uint64_t made = 0;
    for (int c = 0; c < kCallers; ++c) made += g_tally.made[c];
    if (made == 0 && g_registry.ForCap() == 0) return;  // nothing of the mod's yet: quiet
    char line[1400];
    size_t at = 0;
    for (int c = 0; c < kCallers; ++c) {
        const Filter f = ByCaller(static_cast<Caller>(c));
        uint64_t refused = 0;
        for (int r = 0; r < static_cast<int>(Refusal::Count); ++r) refused += g_tally.refused[c][r];
        if (!g_tally.made[c] && !refused && !g_registry.Count(f)) continue;
        const int w = std::snprintf(line + at, sizeof(line) - at,
                                    "%s%s %d alive %d waiting (made %llu, appeared %llu, died %llu, "
                                    "never appeared %llu, refused %llu)",
                                    at ? "; " : "", CallerName(static_cast<Caller>(c)),
                                    g_registry.Alive(f), g_registry.Waiting(f),
                                    static_cast<unsigned long long>(g_tally.made[c]),
                                    static_cast<unsigned long long>(g_tally.appeared[c]),
                                    static_cast<unsigned long long>(g_tally.died[c]),
                                    static_cast<unsigned long long>(g_tally.never[c]),
                                    static_cast<unsigned long long>(refused));
        if (w < 0 || static_cast<size_t>(w) >= sizeof(line) - at) break;
        at += static_cast<size_t>(w);
    }
    const Filter mongol = ByFaction(Faction::Mongol), oni = ByFaction(Faction::Oni),
                 ally = ByFaction(Faction::Ally);
    Log("spawn: persons %s: %llu made by the game, %llu made none, %llu faulted, %llu with no donor, "
        "%llu not in their roster, %llu off, %llu not ready, %llu waited for their encounter, %llu "
        "unsound (kept), %llu never-appeared left (not defeated), %s; %llu with no room to hold, %llu not "
        "their roster's own kind, %llu with no "
        "template, %llu banned (%d faults); the director's backstop passed %llu null rosters (%s); %llu member lines "
        "and %llu end lines not written (at most %d each in %llu s)",
        g_personOn.load() ? (g_personReady.load() ? "on" : "on, NOT ready") : "off (person 0)",
        static_cast<unsigned long long>(g_asked[static_cast<int>(Ask::Made)]),
        static_cast<unsigned long long>(g_asked[static_cast<int>(Ask::NoPerson)]),
        static_cast<unsigned long long>(g_asked[static_cast<int>(Ask::Faulted)]),
        static_cast<unsigned long long>(g_asked[static_cast<int>(Ask::NoDonor)]),
        static_cast<unsigned long long>(g_asked[static_cast<int>(Ask::NoIndex)]),
        static_cast<unsigned long long>(g_asked[static_cast<int>(Ask::Off)]),
        static_cast<unsigned long long>(g_asked[static_cast<int>(Ask::NotReady)]),
        static_cast<unsigned long long>(g_asked[static_cast<int>(Ask::EncounterWait)]),
        static_cast<unsigned long long>(g_unsound), static_cast<unsigned long long>(g_leftUnappeared),
        g_calm.Ok(now) ? "in play" : "PAUSED (not in play, or Jin down)",
        static_cast<unsigned long long>(g_asked[static_cast<int>(Ask::NoHold)]),
        static_cast<unsigned long long>(g_asked[static_cast<int>(Ask::NotOwnKind)]),
        static_cast<unsigned long long>(g_asked[static_cast<int>(Ask::NoTemplate)]),
        static_cast<unsigned long long>(g_asked[static_cast<int>(Ask::Banned)]), g_personFaults,
        static_cast<unsigned long long>(g_nullRosters.load()),
        g_directorGuard ? "on" : "NOT installed",
        static_cast<unsigned long long>(g_madeLines.skipped()),
        static_cast<unsigned long long>(g_endLines.skipped()), kMemberLines,
        static_cast<unsigned long long>(kMemberLineMs / 1000));
    Log("spawn: our persons: %d live in the table (%llu not kept: full), %llu ended with their roster, "
        "%llu left to the game when calm play stopped, %llu end faults; rosters held %d (%llu taken, %llu let go, "
        "%llu NOT held); roster ends seen %llu",
        g_people.count(), static_cast<unsigned long long>(g_people.full()),
        static_cast<unsigned long long>(g_endedWithRoster),
        static_cast<unsigned long long>(g_endedOutOfPlay), static_cast<unsigned long long>(g_endFaults),
        g_holds.count(), static_cast<unsigned long long>(g_holdsTaken),
        static_cast<unsigned long long>(g_holdsLet), static_cast<unsigned long long>(g_holdsFailed),
        static_cast<unsigned long long>(g_rosterEnds));
    Log("spawn: encounter lists: %llu ended-roster slot(s) and %llu null slot(s) taken out of encounters "
        "with persons of ours (%llu faults); the walk's second net passed %llu null(s) (%s)",
        static_cast<unsigned long long>(g_listOut), static_cast<unsigned long long>(g_nullsOut),
        static_cast<unsigned long long>(g_weakFaults),
        static_cast<unsigned long long>(g_walkNulls.load()), g_walkGuard ? "on" : "NOT installed");
    {
        int kept = 0;
        {
            std::lock_guard lock(g_rescueLock);
            kept = g_rescued.count();
        }
        Log("spawn: rosters destroyed before their end: %llu kept (%d still kept, %llu let go after the "
            "game ended them, %llu NOT kept: table full); guard %s",
            static_cast<unsigned long long>(g_rescues.load()), kept,
            static_cast<unsigned long long>(g_rescuesLetGo.load()),
            static_cast<unsigned long long>(g_rescueFull.load()),
            g_rosterFreeGuard ? "on" : "NOT installed");
    }
    Log("spawn: per-member arrays: %llu grown after members of ours; the net at +0xB4C490 grew %llu "
        "(%llu faults; crash 13's release, 0 expected) (%s); save-slot writes past their array skipped "
        "%llu (%s)",
        static_cast<unsigned long long>(g_slotsGrown.load()),
        static_cast<unsigned long long>(g_slotNetHits.load()),
        static_cast<unsigned long long>(g_slotNetFaults.load()), g_slotNet ? "on" : "NOT installed",
        static_cast<unsigned long long>(g_saveNetSkips.load()), g_saveNet ? "on" : "NOT installed");
    Log("spawn: save component arrays: %llu grown after members of ours (%llu with none to grow); grown at "
        "the game's writes: state %llu, flag %llu, save slot %llu (0 expected); writes past them skipped: "
        "state %llu, flag %llu (0 expected); %llu grow faults (%s; nets %s, %s)",
        static_cast<unsigned long long>(g_saveMakeGrows.load()),
        static_cast<unsigned long long>(g_saveMakeNone.load()),
        static_cast<unsigned long long>(g_saveWriteGrows[0].load()),
        static_cast<unsigned long long>(g_saveWriteGrows[1].load()),
        static_cast<unsigned long long>(g_saveWriteGrows[2].load()),
        static_cast<unsigned long long>(g_saveWriteSkips[0].load()),
        static_cast<unsigned long long>(g_saveWriteSkips[1].load()),
        static_cast<unsigned long long>(g_saveGrowFaults.load()),
        g_saveArraysReady.load() ? "ready" : "NOT ready", g_stateNet ? "on" : "NOT installed",
        g_flagNet ? "on" : "NOT installed");
    Log("spawn: cleanup: %llu forgotten members cleared (%d left for the game to unload%s; a removal "
        "from a roster's list: %s)",
        static_cast<unsigned long long>(g_leftCleared), g_left.count(),
        g_left.full() ? ", some NOT tracked: the table was full" : "",
        kHaveMemberRemove ? "on" : "none in the game's roster code, so only at the roster's end");
    Log("spawn: %d of the mod's members (cap %d), budget %.1f, %.0f fps (guard %.0f); Mongol %d "
        "alive %d waiting, made %llu, deaths seen %llu; Oni %d alive %d waiting, made %llu, deaths "
        "seen %llu; Ally %d alive %d waiting, made %llu, down %llu; by caller: %s",
        g_registry.ForCap(), g_cap.load(), static_cast<double>(g_budget.tokens()), g_rate.Fps(),
        static_cast<double>(g_fps.load()), g_registry.Alive(mongol), g_registry.Waiting(mongol),
        static_cast<unsigned long long>(g_tally.madeBy[0]),
        static_cast<unsigned long long>(g_tally.diedBy[0]), g_registry.Alive(oni),
        g_registry.Waiting(oni), static_cast<unsigned long long>(g_tally.madeBy[1]),
        static_cast<unsigned long long>(g_tally.diedBy[1]), g_registry.Alive(ally),
        g_registry.Waiting(ally), static_cast<unsigned long long>(g_tally.madeBy[2]),
        static_cast<unsigned long long>(g_tally.diedBy[2]), at ? line : "none");
    g_lastMadeSum = made;
    (void)now;
}

}  // namespace

std::recursive_mutex& Lock() { return g_lock; }

void SetGame(uintptr_t base, bool ready) {
    g_base.store(base);
    g_ready.store(ready);
    Log("spawn: the spawn system %s (one path for the groups, the horde, legends, the Oni groups, "
        "the fortress and the clones)",
        ready ? "ready" : "NOT ready (the roster code is not as expected: nothing is made)");
    const bool member = ready && CodeMatches(kMemberPersonAt, kMemberPersonCode, sizeof(kMemberPersonCode));
    const bool maker = ready && CodeMatches(kPersonMakerAt, kPersonMakerCode, sizeof(kPersonMakerCode));
    const bool matrix =
        ready && CodeMatches(kSetWorldMatrixAt, kSetWorldMatrixCode, sizeof(kSetWorldMatrixCode));
    const bool setters = ready && CodeMatches(kSetVelocityAt, kSetterCode, sizeof(kSetterCode)) &&
                         CodeMatches(kSetSpinAt, kSetterCode, sizeof(kSetterCode));
    g_recordReady.store(ready && CodeMatches(kKindRecordAt, kKindRecordCode, sizeof(kKindRecordCode)));
    g_endReady.store(ready && CodeMatches(kEndEntityAt, kEndEntityCode, sizeof(kEndEntityCode)));
    g_weakReady.store(ready && CodeMatches(kWeakRegAt, kWeakRegCode, sizeof(kWeakRegCode)) &&
                      CodeMatches(kWeakUnregAt, kWeakUnregCode, sizeof(kWeakUnregCode)));
    // Our persons are made only if they can be ended with their group (the entity end) and their
    // encounters kept null-free (the weak calls, crash 12).
    g_personReady.store(member && maker && matrix && setters && g_recordReady.load() &&
                        g_endReady.load() && g_weakReady.load());
    // The backstop: installed with the person path, removed with the system.
    if (!ready) {
        g_directorGuard = {};
    } else if (g_personReady.load() && !g_directorGuard &&
               CodeMatches(kDirectorRosterAt, kDirectorRosterCode, sizeof(kDirectorRosterCode)) &&
               CodeMatches(kDirectorNextAt, kDirectorNextCode, sizeof(kDirectorNextCode))) {
        g_directorGuard =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kDirectorRosterAt), &OnDirectorRoster);
    }
    Log("spawn: the encounter director's backstop (+0xA4B5F5: a null roster is passed over) %s",
        g_directorGuard ? "installed" : "NOT installed");
    // The second net (crash 12), with or without persons: the director's other walk.
    if (!ready) {
        g_walkGuard = {};
    } else if (!g_walkGuard && CodeMatches(kWalkRosterAt, kWalkRosterCode, sizeof(kWalkRosterCode)) &&
               CodeMatches(kWalkNextAt, kWalkNextCode, sizeof(kWalkNextCode))) {
        g_walkGuard = safetyhook::create_mid(reinterpret_cast<void*>(base + kWalkRosterAt), &OnWalkRoster);
    }
    // The script waits' net (crash 2026-12-11 16:43:54), with or without persons.
    if (!ready) {
        g_waitGuard = {};
    } else if (!g_waitGuard && CodeMatches(kWaitObjectAt, kWaitObjectCode, sizeof(kWaitObjectCode)) &&
               CodeMatches(kWaitNextAt, kWaitNextCode, sizeof(kWaitNextCode))) {
        g_waitGuard = safetyhook::create_mid(reinterpret_cast<void*>(base + kWaitObjectAt), &OnWaitObject);
    }
    Log("spawn: the script waits' net (+0x5759B0: an id gone from the script VM's table is passed "
        "over, logged) %s",
        g_waitGuard ? "installed" : "NOT installed");
    // Crash 13's guard: no roster destroyed before its end.
    if (!ready) {
        g_rosterFreeGuard = {};
    } else if (!g_rosterFreeGuard && CodeMatches(kRosterFreeAt, kRosterFreeCode, sizeof(kRosterFreeCode)) &&
               Get<uintptr_t>(base + horde::kRosterVtable + 0x10, 0) == base + kRosterFreeAt) {
        g_rosterFreeGuard =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kRosterFreeAt), &OnRosterFreeHook);
    }
    // Crash 13's root: the per-member array grown after each member of ours (CallMake), and the
    // nets at its unchecked read and at the save component's write. Without these bytes no member
    // is made (Spawn refuses), since every member of ours would be past the array.
    g_slotsReady.store(ready && CodeMatches(kResizeSlotsAt, kResizeSlotsCode, sizeof(kResizeSlotsCode)) &&
                       CodeMatches(kGameResizeCallAt, kGameResizeCallCode, sizeof(kGameResizeCallCode)) &&
                       CodeMatches(kSlotReadAt, kSlotReadCode, sizeof(kSlotReadCode)));
    if (!ready) {
        g_slotNet = {};
        g_saveNet = {};
    } else {
        if (!g_slotNet && g_slotsReady.load() && CodeMatches(kSlotNetAt, kSlotNetCode, sizeof(kSlotNetCode))) {
            g_slotNet = safetyhook::create_mid(reinterpret_cast<void*>(base + kSlotNetAt), &OnSlotNet);
        }
        if (!g_saveNet && CodeMatches(kSaveWriteAt, kSaveWriteCode, sizeof(kSaveWriteCode)) &&
            CodeMatches(kSaveReadAt, kSaveReadCode, sizeof(kSaveReadCode))) {
            g_saveNet = safetyhook::create_mid(reinterpret_cast<void*>(base + kSaveWriteAt), &OnSaveNet);
        }
    }
    Log("spawn: the roster's per-member array (+0x180): grown after each member of ours with the game's "
        "resize (+0xB4D4F0) %s; the net at its read (+0xB4C490) %s; the save-slot write's net (+0xB4D9A6) %s",
        g_slotsReady.load() ? "ready" : "NOT as expected (NO member is made)",
        g_slotNet ? "installed" : "NOT installed", g_saveNet ? "installed" : "NOT installed");
    // The save component's per-member arrays: grown after each member of ours and at the game's
    // writes, with the game's own lookup and grow calls; the nets at the two byte writes.
    g_saveArraysReady.store(
        ready && CodeMatches(kSaveLookupAt, kSaveLookupCode, sizeof(kSaveLookupCode)) &&
        CodeMatches(kWorldContextAt, kWorldContextCode, sizeof(kWorldContextCode)) &&
        CodeMatches(kFindComponentAt, kFindComponentCode, sizeof(kFindComponentCode)) &&
        CodeMatches(kSaveSizeLoopAt, kSaveSizeLoopCode, sizeof(kSaveSizeLoopCode)) &&
        CodeMatches(kGrowBytesAt, kGrowBytesCode, sizeof(kGrowBytesCode)) &&
        CodeMatches(kSaveAppendAt, kSaveAppendCode, sizeof(kSaveAppendCode)) &&
        CodeMatches(kGrowSlotsAt, kGrowSlotsCode, sizeof(kGrowSlotsCode)) &&
        CodeMatches(kDirtyAt, kDirtyCode, sizeof(kDirtyCode)));
    if (!ready) {
        g_stateNet = {};
        g_flagNet = {};
    } else {
        if (!g_stateNet && CodeMatches(kStateWriteAt, kStateWriteCode, sizeof(kStateWriteCode))) {
            g_stateNet = safetyhook::create_mid(reinterpret_cast<void*>(base + kStateWriteAt), &OnStateNet);
        }
        if (!g_flagNet && CodeMatches(kFlagWriteAt, kFlagWriteCode, sizeof(kFlagWriteCode))) {
            g_flagNet = safetyhook::create_mid(reinterpret_cast<void*>(base + kFlagWriteAt), &OnFlagNet);
        }
    }
    Log("spawn: the roster save component's per-member arrays (member bytes +0x48, save slots +0x20): "
        "grown after each member of ours and at the game's writes with its own grow calls (+0x6FF040, "
        "+0x5AC600) %s; the nets at the state write (+0xB4DCBF) %s and the flag write (+0xB4A6B4) %s",
        g_saveArraysReady.load() ? "ready" : "NOT as expected (the nets only skip)",
        g_stateNet ? "installed" : "NOT installed", g_flagNet ? "installed" : "NOT installed");
    Log("spawn: the roster destructor's guard (+0xB499E0: a roster never ended is kept until the game "
        "ends it) %s",
        g_rosterFreeGuard ? "installed" : "NOT installed");
    Log("spawn: the director walk's second net (+0xA49D20: a null roster slot is passed over, logged) "
        "%s; encounter lists of ours kept null-free with the game's weak calls (+0x8427A0, +0x842890): %s",
        g_walkGuard ? "installed" : "NOT installed", g_weakReady.load() ? "ready" : "NOT as expected");
    Log("spawn: the person path is %s (the roster's member person +0xB4BA50 %s, the person maker "
        "+0xB941B0 %s, SetWorldMatrix +0x93F2E0 %s, the velocity and spin setters %s); more_enemies.txt "
        "person %s",
        g_personReady.load() ? "ready" : "NOT ready (members only, as before)", member ? "ok" : "NOT as expected",
        maker ? "ok" : "NOT as expected", matrix ? "ok" : "NOT as expected", setters ? "ok" : "NOT as expected",
        g_personOn.load() ? "on" : "off");
}

void SetPersonMode(bool on) {
    if (g_personOn.exchange(on) != on) {
        Log("spawn: more_enemies.txt person %s: %s", on ? "on" : "off",
            on ? "each new member's person is asked of the game and placed beside its group"
               : "members only (their people are never made; docs/SPAWN-NEVER-APPEARS.md)");
    }
}

bool Ready() { return g_ready.load(std::memory_order_relaxed); }

void SetLimits(int cap, float fps) {
    const int was = g_cap.exchange(cap);
    const float wasFps = g_fps.exchange(fps);
    if (was != cap || wasFps != fps) {
        Log("spawn: at most %d of the mod's members alive or waiting at once, none made by the "
            "background callers under %.0f fps, %.0f a second (%.0f at once)",
            cap, static_cast<double>(fps), static_cast<double>(kBudgetPerSecond),
            static_cast<double>(kBudgetBurst));
    }
}

uintptr_t Spawn(const Request& r, const char** why, Refusal* refusal) {
    const char* unused = nullptr;
    const char*& reason = why ? *why : unused;
    Refusal no = Refusal::None;
    Refusal& out = refusal ? *refusal : no;
    const int c = static_cast<int>(r.caller);
    auto refuse = [&](Refusal x) -> uintptr_t {
        out = x;
        reason = RefusalName(x);
        if (c >= 0 && c < kCallers) ++g_tally.refused[c][static_cast<int>(x)];
        return 0;
    };
    if (c < 0 || c >= kCallers) return refuse(Refusal::NotReady);
    std::lock_guard lock(g_lock);
    if (!Ready() || !g_slotsReady.load(std::memory_order_relaxed)) return refuse(Refusal::NotReady);
    const uint64_t now = GetTickCount64();
    g_budget.Refill(now);
    const float fps = g_fps.load(std::memory_order_relaxed);
    const Refusal limit = Admit(r.caller, g_registry.ForCap(), g_cap.load(std::memory_order_relaxed),
                                g_rate.Room(fps), g_budget, g_registry.Full());
    if (limit != Refusal::None) return refuse(limit);
    // The background callers wait; event-driven ones (a wave, a cast, the yard) are as before.
    if (PolicyOf(r.caller).budget && !g_calm.Ok(now)) return refuse(Refusal::Paused);
    if (g_busy.Busy(r.roster, now)) return refuse(Refusal::RosterBusy);
    if (!IsRoster(r.roster)) return refuse(Refusal::RosterGone);
    const uintptr_t manager = Get<uintptr_t>(Base() + horde::kSpawnManager, 0);
    if (!manager) return refuse(Refusal::NotReady);
    uintptr_t entry = r.entry;
    if (!KindAllowed(r.kind, OwnKind(r.roster, r.kind))) return refuse(Refusal::ForeignKind);
    if (entry && r.kind) {
        uint8_t* copy = g_copies[g_nextCopy];
        if (!Read(entry, copy, horde::kEntryStride)) return refuse(Refusal::NoEntry);
        g_nextCopy = (g_nextCopy + 1) % kMostCopies;
        std::memcpy(copy, &r.kind, sizeof(r.kind));
        entry = reinterpret_cast<uintptr_t>(copy);
    }
    const uint64_t kind = entry ? Get<uint64_t>(entry, 0) : 0;
    if (!kind) return refuse(Refusal::NoEntry);
    if (!CallMaySpawn(manager, kind)) return refuse(Refusal::MayNot);
    const int32_t index = Get<int32_t>(r.roster + horde::kMemberCount, -1);
    const uintptr_t member = index >= 0 && index < 4096 ? CallMake(manager, r.roster, entry, index) : 0;
    // The save component's per-member arrays follow the member count too (the heap corruption of
    // 2026-12-11/12: the game's state and flag writes past them).
    if (index >= 0 && index < 4096) GrowSaveAfterMake(r.roster);
    tsv::heapwatch::Event("spawn: a member added to a roster");
    if (!member) return refuse(Refusal::MakeFailed);
    if (PolicyOf(r.caller).budget) g_budget.Take();
    Member m;
    m.member = member;
    m.roster = r.roster;
    m.caller = r.caller;
    m.faction = r.faction;
    m.group = r.group;
    m.madeMs = now;
    Member* kept = g_registry.Add(m);  // room was checked (Admit's Full)
    ++g_tally.made[c];
    ++g_tally.madeBy[static_cast<int>(r.faction)];
    if (g_madeLines.Allow(now)) {
        Log("spawn: made member %p (%s, %s, roster %p, index %d, kind %llX)",
            reinterpret_cast<void*>(member), CallerName(r.caller), FactionName(r.faction),
            reinterpret_cast<void*>(r.roster), index, static_cast<unsigned long long>(kind));
    }
    (void)kept;  // its person is asked at the next looks, a few a look (AskPersons)
    out = Refusal::None;
    reason = "";
    return member;
}

void Tick(bool playing) {
    tsv::heapwatch::Sweep();  // the heap tripwire's 500 ms sweep (the game's thread)
    if (!Ready()) return;
    const uintptr_t base = Base();
    // The frame rate: one sample for each game frame (the clock moved).
    const int32_t clock = Get<int32_t>(base + horde::kClock, 0);
    if (clock != g_lastClock) {
        LARGE_INTEGER now{}, frequency{};
        QueryPerformanceCounter(&now);
        QueryPerformanceFrequency(&frequency);
        if (g_lastFrame.QuadPart && frequency.QuadPart) {
            g_rate.Add(static_cast<double>(now.QuadPart - g_lastFrame.QuadPart) * 1000.0 /
                       static_cast<double>(frequency.QuadPart));
        }
        g_lastFrame = now;
        g_lastClock = clock;
    }
    const uint64_t now = GetTickCount64();
    if (now - g_lastLook < kLookMs) return;
    g_lastLook = now;
    std::lock_guard lock(g_lock);
    g_budget.Refill(now);
    // Crash 6: nothing that calls into the game while it is not in play or Jin is down.
    const uintptr_t jin = Get<uintptr_t>(base + horde::kLocalHero, 0);
    g_calm.Update(playing && jin && PersonAlive(jin), now);
    const bool calm = g_calm.Ok(now);
    // Calm play stopped (Jin down or dead, a warp, out of play): our persons are let go of, NOT
    // ended. They are left to the game, which ends them with their roster or in the world's unload,
    // as it does its own people.
    // Ending them here with the game's entity end (+0x849E30), from outside the game's own order,
    // was the common root of the death and teardown crashes: 2026-12-10 19:29 (crash 13), and
    // 2026-12-11 15:14:43, 16:43:54 and 17:02:42. Each came 5 to 54 s after this end of 6 to 14 of
    // our persons, and no session without it crashed. What the game still held of them turned
    // into freed memory: a CUi's animation list called a freed element's [vtable+0x48] = 0
    // (15:14), a script wait read an id gone from the script VM (16:43), and the small-block heap's
    // free list was corrupted (17:02, a link with its byte +4 zeroed). The ending was a workaround
    // for crashes 8 and 10, whose root was a roster destroyed before its end (crash 13), held by
    // RescuedRosters since.
    if (CalmEnded(g_wasCalm, calm) || (!playing && g_people.count())) {
        uintptr_t ps[MadePeople::kSize] = {};
        const int n = g_people.Take(0, 0, ps, MadePeople::kSize);
        g_endedOutOfPlay += static_cast<uint64_t>(n);
        if (n) {
            tsv::heapwatch::Event("spawn: our persons let go (calm play stopped)");
            Log("spawn: calm play stopped (Jin down or dead, or out of play): %d person(s) of ours let "
                "go of, left to the game (their roster's end or the world's unload ends them)",
                n);
        }
    }
    g_wasCalm = calm;
    LetGoRescued();  // crash 13: rescued rosters the game has ended since
    CompactOurEncounters(now);  // crash 12: no null left where our persons stand
    if (calm) {
        AskPersons();
        LetGoHolds(now);  // lets go of any hold left (none are taken since crash 12)
    }
    StepMembers(now, calm);
    ViewMinute(now);
    if (playing) Census(now);
    PublishOniWaiting();
    if (now - g_lastSummary >= kSummaryMs) {
        g_lastSummary = now;
        Summary(now);
    }
}

const horde::FrameRate& Rate() { return g_rate; }

void SetViewRule(const spawnview::Rule& rule) {
    std::lock_guard lock(g_lock);
    const bool changed = rule.halfDeg != g_viewRule.halfDeg || rule.los != g_viewRule.los ||
                         rule.nearestM != g_viewRule.nearestM;
    g_viewRule = rule;
    if (changed) {
        if (!rule.On()) {
            Log("spawn: never in view: the rule NOT used (zones.txt view off): persons beside their group as before");
        } else {
            Log("spawn: never in view: the mod's hostile persons appear more than %.0f deg from the headset's gaze%s, "
                "never nearer than %.0f m to the eyes; none such near their group: they wait (at most %.0f s more)",
                static_cast<double>(rule.halfDeg), rule.los ? " or with the world between (a ray)" : "",
                static_cast<double>(rule.nearestM), static_cast<double>(spawnview::kMostWaitMs) / 1000.0);
        }
    }
}

spawnview::Rule ViewRule() {
    std::lock_guard lock(g_lock);
    return g_viewRule;
}

void NoteView(const float eye[3], float gaze, uintptr_t ignore) {
    if (!eye || !std::isfinite(eye[0]) || !std::isfinite(eye[1]) || !std::isfinite(eye[2]) || !std::isfinite(gaze)) {
        return;
    }
    std::lock_guard lock(g_lock);
    std::memcpy(g_viewEye, eye, sizeof(g_viewEye));
    g_viewYaw = gaze;
    g_viewIgnore = ignore;
    g_viewAtMs = GetTickCount64();
}

int TakeNotes(Caller c, Note* out, int most) {
    const int i = static_cast<int>(c);
    if (i < 0 || i >= kCallers || !out) return 0;
    std::lock_guard lock(g_lock);
    return g_inbox[i].Take(out, most);
}

int Count(const Filter& f) {
    std::lock_guard lock(g_lock);
    return g_registry.Count(f);
}

int AliveCount(const Filter& f) {
    std::lock_guard lock(g_lock);
    return g_registry.Alive(f);
}

int CapCount() {
    std::lock_guard lock(g_lock);
    return g_registry.ForCap();
}

int Cap() { return g_cap.load(std::memory_order_relaxed); }

bool IsOurs(uintptr_t member, Caller* caller) {
    if (!member) return false;
    std::lock_guard lock(g_lock);
    const Member* m = g_registry.Find(member);
    if (m && caller) *caller = m->caller;
    return m != nullptr;
}

bool Record(uintptr_t member, Member* out) {
    std::lock_guard lock(g_lock);
    const Member* m = g_registry.Find(member);
    if (m && out) *out = *m;
    return m != nullptr;
}

const char* Release(uintptr_t member, const char* who, bool enemy) {
    if (!member) return "no member";
    std::lock_guard lock(g_lock);
    const Member* m = g_registry.Find(member);
    if (!m) return "not one of the mod's members now (left to the game)";
    const uintptr_t roster = m->roster;
    if (!Hostile(m->faction) && !enemy) {
        // Still Jin's side when it falls (the defeat below), and after the registry forgets it.
        g_releasedAllies.Add(m->person ? m->person : Get<uintptr_t>(member + horde::kMemberPerson, 0));
    }
    const char* done = "";
    if (!IsRoster(roster)) {
        done = "its roster went (left to the game)";
    } else {
        const uintptr_t person = Get<uintptr_t>(member + horde::kMemberPerson, 0);
        // Never the game's defeat, with a person or not (the owner, 2026-12-10): left as it is.
        (void)person;
        done = LeaveMember(nullptr, roster, member);
    }
    g_registry.Remove(member);
    return done;
}

bool PlaceOurs(uintptr_t person, const float at[3], float yaw) {
    if (!person || !PlaceOk(at) || !std::isfinite(yaw) || !g_personReady.load(std::memory_order_relaxed)) return false;
    std::lock_guard lock(g_lock);
    if (!g_registry.FindPerson(person) || !IsPerson(person) || !PersonAlive(person)) return false;
    const float c = std::cos(yaw), s = std::sin(yaw);
    const float axes[12] = {c, s, 0.0f, 0.0f, -s, c, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};
    alignas(16) float matrix[16] = {};
    PersonMatrix(axes, at, matrix);
    return CallPlacePerson(person, matrix);
}

bool PoseOf(uintptr_t person, float at[3], float* yaw) {
    float m[16] = {};
    if (!person || !IsPerson(person) || !Read(person + horde::kPlace, at, sizeof(float) * 3) || !PlaceOk(at) ||
        !Read(person + kWorldMatrix, m, sizeof(m)) || !std::isfinite(m[0] + m[1])) {
        return false;
    }
    if (yaw) *yaw = std::atan2(m[1], m[0]);
    return true;
}

void RosterEnded(uintptr_t roster) {
    tsv::heapwatch::Event("spawn: a roster with members of ours ended");
    std::lock_guard lock(g_lock);
    ++g_rosterEnds;
    g_leftCleared += static_cast<uint64_t>(g_left.RosterEnded(roster));
    // Crash 12: the encounters of ours that list it, found before its persons leave the table (its
    // own encounter among them), and it is taken out of them below, before its end clears the slots.
    uintptr_t encs[MadePeople::kSize + 1] = {};
    int k = OurEncounterList(encs, MadePeople::kSize);
    {
        const uintptr_t own = Get<uintptr_t>(roster + kRosterEncounter, 0);
        bool have = false;
        for (int i = 0; i < k; ++i) have = have || encs[i] == own;
        if (own && !have && g_people.HasGroup(roster, own)) encs[k++] = own;
    }
    // Our persons of its encounter (its group) end with it, before it lets anything go, as the
    // game's own people leave with their group (docs: "The game's bookkeeping").
    {
        uintptr_t ps[MadePeople::kSize] = {};
        const uintptr_t encounter = Get<uintptr_t>(roster + kRosterEncounter, 0);
        const int n = g_people.Take(roster, encounter, ps, MadePeople::kSize);
        int ended = 0;
        for (int i = 0; i < n; ++i) {
            if (!IsPerson(ps[i])) continue;
            if (CallEndEntity(ps[i])) {
                ++ended;
            } else {
                ++g_endFaults;
            }
        }
        g_endedWithRoster += static_cast<uint64_t>(ended);
        if (n && g_endLines.Allow(GetTickCount64())) {
            Log("spawn: roster %p (encounter %p) ended: %d of our %d person(s) of its group ended with "
                "it (the game's end of an entity tree, +0x849E30)",
                reinterpret_cast<void*>(roster), reinterpret_cast<void*>(encounter), ended, n);
        }
    }
    for (int i = 0; i < k; ++i) {
        const int out = TakeOut(encs[i], roster);
        g_listOut += static_cast<uint64_t>(out);
        if (out && g_endLines.Allow(GetTickCount64())) {
            Log("spawn: roster %p ended: taken out of encounter %p's lists (%d slot(s); its own "
                "encounter %p), where persons of ours stood: no null left for its director",
                reinterpret_cast<void*>(roster), reinterpret_cast<void*>(encs[i]), out,
                reinterpret_cast<void*>(Get<uintptr_t>(roster + kRosterEncounter, 0)));
        }
    }
}

void ForgetRoster(uintptr_t roster) {
    std::lock_guard lock(g_lock);
    g_registry.ForgetRoster(roster);
}

bool MaySpawn(uint64_t kind, bool* answer) {
    const uintptr_t manager = Ready() ? Get<uintptr_t>(Base() + horde::kSpawnManager, 0) : 0;
    if (!manager || !answer) return false;
    *answer = CallMaySpawn(manager, kind);
    return true;
}

bool KindLoaded(uint64_t kind, bool* loaded) {
    const uintptr_t manager = Ready() ? Get<uintptr_t>(Base() + horde::kSpawnManager, 0) : 0;
    if (!manager || !loaded || !g_recordReady.load(std::memory_order_relaxed)) return false;
    const uintptr_t record = CallKindRecord(manager, kind);
    *loaded = record && (Get<uintptr_t>(record + 0x8, 0) || Get<uintptr_t>(record + 0x10, 0));
    return true;
}

uintptr_t EntryOf(uintptr_t roster, uintptr_t member) {
    const uintptr_t data = Get<uintptr_t>(roster + horde::kRosterData, 0);
    const uintptr_t entries = Get<uintptr_t>(data + horde::kEntries, 0);
    const int32_t n = Get<int32_t>(data + horde::kEntryCount, 0);
    uint8_t mine[0x28];
    if (!data || !entries || n <= 0 || !Read(member + horde::kMemberKind, mine, sizeof(mine))) {
        return 0;
    }
    uintptr_t sameKind = 0;
    for (int i = 0; i < n && i < kMostEntriesRead; ++i) {
        const uintptr_t e = entries + static_cast<uintptr_t>(i) * horde::kEntryStride;
        uint8_t theirs[0x28];
        if (!Read(e, theirs, sizeof(theirs))) return 0;
        if (std::memcmp(mine, theirs, sizeof(mine)) == 0) return e;
        if (!sameKind && std::memcmp(mine, theirs, 8) == 0) sameKind = e;
    }
    return sameKind;
}

bool IsRoster(uintptr_t roster) { return roster && VtableRva(roster) == horde::kRosterVtable; }

Faction FactionOfPerson(uintptr_t person) {
    if (!person) return Faction::Mongol;
    {
        std::lock_guard lock(g_lock);
        if (const Member* m = g_registry.FindPerson(person)) return m->faction;
        if (g_releasedAllies.Has(person)) return Faction::Ally;
    }
    return FactionOfArchetype(Get<int32_t>(person + horde::kArchetype, -1));
}

bool IsAllyPerson(uintptr_t person) {
    if (!person) return false;
    std::lock_guard lock(g_lock);
    return AllyLocked(person);
}

bool IsModMade(uintptr_t person) {
    if (!person) return false;
    std::lock_guard lock(g_lock);
    return g_registry.FindPerson(person) != nullptr;
}

int DeathsSince(uint64_t* cursor, Death* out, int most) {
    std::lock_guard lock(g_lock);
    return g_deaths.Since(cursor, out, most);
}

int OniPeople(uintptr_t* who, float (*at)[3], int most) {
    std::lock_guard lock(g_lock);
    int n = 0;
    g_registry.ForEach([&](const Member& m) {
        if (n >= most || m.faction != Faction::Oni || m.life != Life::Alive || !m.person ||
            !m.atKnown) {
            return;
        }
        if (who) who[n] = m.person;
        if (at) std::memcpy(at[n], m.at, sizeof(m.at));
        ++n;
    });
    return n;
}

int HostileAliveNear(const float at[3], float cm) {
    if (!at) return 0;
    std::lock_guard lock(g_lock);
    int n = 0;
    g_registry.ForEach([&](const Member& m) {
        if (!Hostile(m.faction) || m.life != Life::Alive || !m.person || !m.atKnown) return;
        const float dx = m.at[0] - at[0], dy = m.at[1] - at[1];
        if (dx * dx + dy * dy <= cm * cm) ++n;
    });
    return n;
}

int OniWaitingMembers(uintptr_t* out, int most) {
    int n = 0;
    for (int i = 0; i < kMostOniWaiting && n < most; ++i) {
        const uintptr_t m = g_oniWaiting[i].load(std::memory_order_relaxed);
        if (m) out[n++] = m;
    }
    return n;
}

}  // namespace tsv::spawnsys
