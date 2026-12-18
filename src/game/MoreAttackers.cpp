#include "game/MoreAttackers.h"
#include "game/InstructionHook.h"

#include <windows.h>
#include <intrin.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/BrutePressGame.h"
#include "game/RescueGame.h"
#include "game/WaveTrace.h"

namespace tsv::attackers {
namespace {

// The game's code that the changes rely on, byte for byte (build v1053.9.0623.1807).
struct Code {
    uintptr_t offset;
    const uint8_t* bytes;
    size_t size;
};
template <size_t N>
constexpr Code Bytes(uintptr_t offset, const uint8_t (&bytes)[N]) {
    return {offset, bytes, N};
}

// lea rdx,[kMeleeBudget] in the melee chooser (+0xAE8FB0), and lea rcx,[kMeleeBudget] in
// the cost of a group (+0xAEBD80).
constexpr uint8_t kBudgetUse[] = {0x48, 0x8D, 0x15, 0x97, 0xB6, 0x74, 0x00};
constexpr uint8_t kCostUse[] = {0x48, 0x8D, 0x0D, 0x3F, 0x88, 0x74, 0x00};
// lea rax,[image]; movss xmm6,[rax+rcx*4+kArchers(+0x10)] in the archer chooser.
constexpr uint8_t kArcherUse[] = {0x48, 0x8D, 0x05, 0xDE, 0x61, 0x51, 0xFF, 0xF3,
                                  0x0F, 0x10, 0xB4, 0x88, 0x20, 0x4A, 0x23, 0x01};
constexpr uint8_t kArcherUse2[] = {0x48, 0x8D, 0x05, 0xC4, 0x61, 0x51, 0xFF, 0xF3,
                                   0x0F, 0x10, 0xB4, 0x88, 0x10, 0x4A, 0x23, 0x01};
// test al,al; je; mov rax,[rbp-0x48]; cmp rax,[local hero]; mov eax,1; cmove ebx,eax
constexpr uint8_t kOneArcherCode[] = {0x84, 0xC0, 0x74, 0x13, 0x48, 0x8B, 0x45, 0xB8,
                                      0x48, 0x3B, 0x05, 0x6B, 0x1D, 0x9F, 0x02, 0xB8,
                                      0x01, 0x00, 0x00, 0x00, 0x0F, 0x44, 0xD8};
constexpr uintptr_t kOneArcherCodeAt = 0xAE9EB6;

// SetMeleeWave(director, list), the native side of the script's SET_MELEE_ATTACK_WAVE.
constexpr uintptr_t kSetMeleeWave = 0xAF2FF0;
constexpr uint8_t kSetMeleeWaveCode[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74,
                                         0x24, 0x18, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48,
                                         0x83, 0xEC, 0x20, 0x4C, 0x8B, 0xFA, 0x48, 0x8B,
                                         0xF1, 0x8B, 0x91, 0x08, 0x0D, 0x00, 0x00};
// SetArrowWave(director, archers, melee): SET_ARROW_ATTACK_WAVE. Archers shoot (role 3)
// and the melee list attacks (role 0) in the same wave.
constexpr uintptr_t kSetArrowWave = 0xAF1FC0;
constexpr uint8_t kSetArrowWaveCode[] = {0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24,
                                         0x20, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x30, 0x49, 0x8B,
                                         0xE8, 0x4C, 0x8B, 0xF2, 0x48, 0x8B, 0xF9};
// ChooseArchers(director, out): CHOOSE_RANGED_ATTACKERS, with the counts above.
constexpr uintptr_t kChooseArchers = 0xAE97D0;
constexpr uint8_t kChooseArchersCode[] = {0x4C, 0x8B, 0xDC, 0x55, 0x57, 0x41, 0x57,
                                          0x49, 0x8D, 0xAB, 0x38, 0xFF, 0xFF, 0xFF,
                                          0x48, 0x81, 0xEC, 0xB0, 0x01, 0x00, 0x00};
// The only places that could make the out list bigger, which the mod's own list must never
// need: they grow it only past its capacity (+0x14).
constexpr uint8_t kGrowForMembers[] = {0x8B, 0x91, 0x38, 0x04, 0x00, 0x00};  // +0xAE9816
constexpr uint8_t kGrowCheck[] = {0x3B, 0x50, 0x14, 0x7E, 0x08};             // +0xAE9826
constexpr uint8_t kPickGrow[] = {0x45, 0x3B, 0x68, 0x14, 0x7E, 0x0B};        // +0xAE7DD8
constexpr uint8_t kPickPush[] = {0x41, 0x3B, 0x4C, 0x24, 0x14, 0x7E, 0x64};  // +0xAE8124
// The script's SET_MELEE_ATTACK_WAVE calls SetMeleeWave from here (two calls). Only those
// waves are changed: the game's own melee waves (attack requests) are left alone.
constexpr uint8_t kScriptCall1[] = {0xE8, 0xEA, 0xD3, 0xDF, 0xFF, 0x48, 0x83, 0xC4, 0x48, 0xC3};
constexpr uint8_t kScriptCall2[] = {0xE8, 0xD2, 0xD3, 0xDF, 0xFF, 0x48, 0x83, 0xC4, 0x48, 0xC3};
constexpr uintptr_t kScriptReturn1 = 0xCF5C06, kScriptReturn2 = 0xCF5C1E;

// Archers not counted. The melee chooser reads the current wave's kind and jumps by the
// byte table (+0xAE9010..+0xAE906F); the three targets set the rule (1, 0, -1) in r12d.
constexpr uint8_t kRuleCode[] = {
    0x45, 0x39, 0xB7, 0x54, 0x04, 0x00, 0x00, 0x74, 0x51, 0x41, 0x8B, 0x87, 0x50, 0x04, 0x00,
    0x00, 0x25, 0x0F, 0x00, 0x00, 0x80, 0x7D, 0x07, 0xFF, 0xC8, 0x83, 0xC8, 0xF0, 0xFF, 0xC0,
    0x48, 0x98, 0x49, 0x8B, 0x8C, 0xC7, 0x58, 0x04, 0x00, 0x00, 0x48, 0x8B, 0x01, 0xFF, 0x50,
    0x30, 0x83, 0xF8, 0x11, 0x77, 0x27, 0x48, 0x8D, 0x15, 0xB6, 0x6F, 0x51, 0xFF, 0x48, 0x98,
    0x0F, 0xB6, 0x84, 0x02, 0x68, 0x95, 0xAE, 0x00, 0x8B, 0x8C, 0x82, 0x5C, 0x95, 0xAE, 0x00,
    0x48, 0x03, 0xCA, 0xFF, 0xE1, 0x44, 0x8B, 0xE3, 0xEB, 0x0B, 0x45, 0x8B, 0xE6, 0xEB, 0x06,
    0x41, 0xBC, 0xFF, 0xFF, 0xFF, 0xFF};
constexpr uintptr_t kRuleCodeAt = 0xAE9010;
// The three jump targets (+0xAE9060 r12d = 1, +0xAE9065 0, +0xAE906A -1).
constexpr uint8_t kRuleTargets[] = {0x60, 0x90, 0xAE, 0x00, 0x65, 0x90, 0xAE, 0x00,
                                    0x6A, 0x90, 0xAE, 0x00};
constexpr uintptr_t kRuleTargetsAt = 0xAE955C;
// The rule only changes how groups are scored (+0xAEBCB7) and whether the last attackers
// are kept (+0xAE9396).
constexpr uint8_t kRuleScore[] = {0x45, 0x85, 0xE4, 0x74, 0x42, 0x41, 0x83, 0xFC, 0x01, 0x75, 0x67};
constexpr uint8_t kRuleKeep[] = {0x45, 0x85, 0xE4, 0x0F, 0x85, 0xED, 0x00, 0x00, 0x00};

// ChooseMelee(director, withOthers, trainer, rule, out): CHOOSE_MELEE_ATTACKERS, as the
// game's CHOOSE_ATTACKERS_FROM_WAVEK calls it for a melee wave (1, -1, -1). It makes the
// out list at least 4 long (+0xAE8FEF) and adds to it only past its capacity (+0xA3FFCF).
constexpr uintptr_t kChooseMelee = 0xAE8FB0;
constexpr uint8_t kChooseMeleeCode[] = {
    0x48, 0x8B, 0xC4, 0x88, 0x50, 0x10, 0x55, 0x57, 0x41, 0x55, 0x48, 0x8D, 0x6C, 0x24, 0x80,
    0x48, 0x81, 0xEC, 0x80, 0x01, 0x00, 0x00, 0x48, 0x89, 0x58, 0x08, 0x41, 0x8B, 0xF8, 0x48,
    0x89, 0x70, 0xE0, 0xBE, 0x04, 0x00, 0x00, 0x00, 0x4C, 0x89, 0x60, 0xD8, 0x45, 0x8B, 0xE1,
    0x4C, 0x89, 0x70, 0xD0, 0x4C, 0x89, 0x78, 0xC8, 0x4C, 0x8B, 0xF9, 0x48, 0x8B, 0x85, 0xC0,
    0x00, 0x00, 0x00, 0x39, 0x70, 0x14, 0x7D, 0x0A};
constexpr uint8_t kMeleeAppend[] = {0xE8, 0xFD, 0x6A, 0xF5, 0xFF};  // +0xAE94AE
constexpr uint8_t kAppendGrow[] = {0x3B, 0x4B, 0x14, 0x7E, 0x69};   // +0xA3FFCF
// The script's SET_ARROW_ATTACK_WAVE calls SetArrowWave from here (two calls).
constexpr uint8_t kArrowCall1[] = {0xE8, 0x22, 0x9F, 0xE0, 0xFF, 0x48, 0x83, 0xC4, 0x68, 0xC3};
constexpr uint8_t kArrowCall2[] = {0xE8, 0x07, 0x9F, 0xE0, 0xFF, 0x48, 0x83, 0xC4, 0x68, 0xC3};
constexpr uintptr_t kArrowReturn1 = 0xCE809E, kArrowReturn2 = 0xCE80B9;

// Crowds. Gather(director, most, withOthers, trainer, out): the melee chooser's candidate
// search (called from +0xAE9105 with 8): up to `most` members of melee kinds (+0xAEC300,
// flags 0x20, and 0x100 with the bool), nearest first, cut where they are much farther than
// the nearest two (curves .data +0x181E148: within 10 m of a nearest at 5 m or less).
// It makes the out list longer only past its capacity (+0xAEC361, +0xAEC856, +0xAEA3E4).
constexpr uintptr_t kGather = 0xAEA2A0;
constexpr uint8_t kGatherCode[] = {0x40, 0x53, 0x57, 0x41, 0x56, 0x48, 0x81, 0xEC, 0xA0, 0x00,
                                   0x00, 0x00, 0x0F, 0x29, 0xB4, 0x24, 0x90, 0x00, 0x00, 0x00,
                                   0x48, 0x8B, 0x05, 0x65, 0x30, 0xEB, 0x00, 0x48, 0x33, 0xC4,
                                   0x48, 0x89, 0x44, 0x24, 0x50, 0x4C, 0x8B, 0xB4, 0x24, 0xE0,
                                   0x00, 0x00, 0x00, 0x48, 0x8B, 0xD9, 0x45, 0x0F};
constexpr uint8_t kGatherCall[] = {0xE8, 0x14, 0x20, 0x00, 0x00};    // +0xAEA2E7
constexpr uint8_t kGatherGrow1[] = {0x3B, 0x51, 0x14, 0x7E, 0x05};   // +0xAEC361
constexpr uint8_t kGatherGrow2[] = {0x3B, 0x4B, 0x14, 0x7E, 0x5C};   // +0xAEC856
constexpr uint8_t kGatherGrow3[] = {0x41, 0x3B, 0x7E, 0x14, 0x7E, 0x0A};  // +0xAEA3E4
// The attackers are copied into lists that grow (+0xCD12A2, +0xAF319B) and read with a
// count; the chooser takes at most 4 of the last ones (+0xAE93AE).
constexpr uint8_t kKeepFour[] = {0x3B, 0xC6, 0x0F, 0x4C, 0xF0};  // +0xAE93AE
// The most attacks: the wave's check, and the table's only reader.
constexpr uint8_t kMostAttacksCheck[] = {0x8B, 0x86, 0xF8, 0x06, 0x00, 0x00, 0x39,
                                         0x86, 0x30, 0x07, 0x00, 0x00, 0x7D, 0x9A};  // +0xCC75C6
constexpr uint8_t kMostAttacksUse[] = {0x48, 0x8D, 0x3D, 0x15, 0xAC, 0xD2, 0x00};    // +0xAF30B4
// At once: the melee wave's update copies the record into the wave (+0xCD3695: movups
// [rbx+0x6F8], movups [rbx+0x708]), compares the attackers with +0x708 (+0xCCD40D: cmp
// r12d,[r15+0x708]; jge), the closers with +0x70C (+0xCCD4AF: cmp eax,[r15+0x70C]; jge),
// and reads the gap +0x710 and the last attack +0x73C (+0xCCD441).
constexpr uint8_t kRecordCopy[] = {0x0F, 0x11, 0x83, 0xF8, 0x06, 0x00, 0x00,
                                   0x0F, 0x11, 0x8B, 0x08, 0x07, 0x00, 0x00};  // +0xCD3695
constexpr uint8_t kAtOnceCheck[] = {0x45, 0x3B, 0xA7, 0x08, 0x07, 0x00, 0x00,
                                    0x0F, 0x8D, 0x88, 0x00, 0x00, 0x00};  // +0xCCD40D
constexpr uint8_t kEngagedCheck[] = {0x41, 0x3B, 0x87, 0x0C, 0x07, 0x00, 0x00, 0x7D, 0x16};  // +0xCCD4AF
constexpr uint8_t kWaveGapUse[] = {0xF3, 0x41, 0x0F, 0x10, 0x8F, 0x10, 0x07, 0x00, 0x00,
                                   0x66, 0x41, 0x0F, 0x6E, 0x87, 0x3C, 0x07, 0x00, 0x00};  // +0xCCD441
// Each enemy's waits (kAttackGaps): its four readers, [image + index*4 + 0x122D2A0].
constexpr uint8_t kGapUse1[] = {0xF3, 0x41, 0x0F, 0x10, 0xB4, 0x94, 0xA0, 0xD2, 0x22, 0x01};  // +0xA79B0C
constexpr uint8_t kGapUse2[] = {0x41, 0x0F, 0x2F, 0x94, 0x94, 0xA0, 0xD2, 0x22, 0x01};        // +0xA79C16
constexpr uint8_t kGapUse3[] = {0xF3, 0x44, 0x0F, 0x10, 0x84, 0x90, 0xA0, 0xD2, 0x22, 0x01};  // +0xA85EA0
constexpr uint8_t kGapUse4[] = {0xF3, 0x0F, 0x10, 0x8C, 0x90, 0xA0, 0xD2, 0x22, 0x01};        // +0xA85F6C
// Archers one after another (MoreAttackers.h). The slot's game function, `mov [rdx],-14400;
// mov rax,rdx; ret` (+0x999890); its one caller, `mov rax,[rdi]; call [rax+0x60]; mov eax,
// [rax]; cmp eax,ebx; cmovg ebx,eax` (+0xAF40C5); the arrow wave's order, `mov rcx,[r15+0x28];
// lea rdx,[rbp+0x67]; mov ebx,[clock]; mov r8,r9; call +0xAF4050; cmp ebx,[rax]; jl; mov
// edx,3` (+0xCCE8D2); the instruction it reads and the shooting role, `mov r10d,[r14+0x50];
// ...; mov eax,[r15+0x6D4]; cmp [rsi],eax` (+0xCCE868); the members, `mov rax,[r15+0x28];
// mov rdi,[rax+0x430]; movsxd rax,[rax+0x438]; lea rsi,[rax+rax*8]; shl rsi,4` (+0xCCE645);
// SetInstruction writing +0x50 and the clock at +0x54 (+0xA84280), and the brain's own 4
// (+0xA873E8); the constructor's vtable (+0xCC380E) and the update in it (+0xCD0BF0).
constexpr uint8_t kNoWaveLimitCode[] = {0xC7, 0x02, 0xC0, 0xC7, 0xFF, 0xFF, 0x48, 0x8B, 0xC2, 0xC3};
constexpr uint8_t kNotBeforeCall[] = {0x48, 0x8B, 0x07, 0xFF, 0x50, 0x60, 0x8B,
                                      0x00, 0x3B, 0xC3, 0x0F, 0x4F, 0xD8};  // +0xAF40C5
// +0xCCE8D2
constexpr uint8_t kArrowOrder[] = {0x49, 0x8B, 0x4F, 0x28, 0x48, 0x8D, 0x55, 0x67, 0x8B, 0x1D, 0x14,
                                   0x05, 0x7D, 0x00, 0x4D, 0x8B, 0xC1, 0xE8, 0x68, 0x57, 0xE2, 0xFF,
                                   0x3B, 0x18, 0x7C, 0x0D, 0xBA, 0x03, 0x00, 0x00, 0x00};
constexpr uint8_t kArrowRole[] = {0x45, 0x8B, 0x56, 0x50, 0x41, 0x8D, 0x42, 0xFC, 0xA9, 0xFD, 0xFF,
                                  0xFF, 0xFF, 0x0F, 0x84, 0x88, 0x00, 0x00, 0x00, 0x41, 0x8B, 0x87,
                                  0xD4, 0x06, 0x00, 0x00, 0x39, 0x06};  // +0xCCE868
constexpr uint8_t kArrowMembers[] = {0x49, 0x8B, 0x47, 0x28, 0x48, 0x8B, 0xB8, 0x30, 0x04,
                                     0x00, 0x00, 0x48, 0x63, 0x80, 0x38, 0x04, 0x00, 0x00,
                                     0x48, 0x8D, 0x34, 0xC0, 0x48, 0xC1, 0xE6, 0x04};  // +0xCCE645
// +0xA84280: its bytes are checked once by the hook's one owner (InstructionHook.h), before the
// training yard's hook there changes them; asked through instrhook::CodeAsExpected.
constexpr uint8_t kBrainDraws[] = {0x83, 0x79, 0x50, 0x04, 0x74, 0x47, 0x4C, 0x8B, 0x41,
                                   0x28, 0xC7, 0x41, 0x50, 0x04, 0x00, 0x00, 0x00, 0x8B,
                                   0x05, 0xF5, 0x79, 0xA1, 0x00, 0x89, 0x41, 0x54};  // +0xA873E8
constexpr uint8_t kArrowVtableUse[] = {0x48, 0x8D, 0x05, 0xBB, 0x40, 0x5E, 0x00};  // +0xCC380E
// The arrow wave's end (vtable +0x50): `cmp [rcx+0x740],0; mov rsi,rcx; je; movss xmm1,
// [rcx+0x6E8]; movd xmm0,[rcx+0x30]`, its longest time and its start.
constexpr uint8_t kArrowEnd[] = {0x40, 0x56, 0x83, 0xB9, 0x40, 0x07, 0x00, 0x00, 0x00, 0x48, 0x8B,
                                 0xF1, 0x0F, 0x84, 0x52, 0x01, 0x00, 0x00, 0xF3, 0x0F, 0x10, 0x89,
                                 0xE8, 0x06, 0x00, 0x00, 0x66, 0x0F, 0x6E, 0x41, 0x30};  // +0xCC78C0
// Melee in ranged waves (MoreAttackers.h): the end of the loop, `xor edx,edx; mov rcx,r14;
// call SetInstruction; add rsi,0x20; lea rax,[rsi-0x10]; cmp rax,rdi; jne` (+0xCCE8F9).
constexpr uint8_t kRangedTail[] = {0x33, 0xD2, 0x49, 0x8B, 0xCE, 0xE8, 0x7D, 0x59, 0xDB,
                                   0xFF, 0x48, 0x83, 0xC6, 0x20, 0x48, 0x8D, 0x46, 0xF0,
                                   0x48, 0x3B, 0xC7, 0x0F, 0x85, 0x4C, 0xFF, 0xFF, 0xFF};
constexpr uintptr_t kRangedTailAt = 0xCCE8F9;
constexpr uintptr_t kSetInstructionAt = 0xA84280, kNotBeforeAt = 0xAF4050;
constexpr uintptr_t kArrowUpdate = 0xCD0BF0, kArrowShot = 0xCC96C0;  // vtable +0x48, +0x88
constexpr uintptr_t kArrowDone = 0xCC78C0;                           // vtable +0x50

// The local hero (Jin), as +0xAE9EBE compares it.
constexpr uintptr_t kLocalHero = 0x34DBC30;
// In the director: the one it fights, its members (stride 0x90) and how many, a pending
// request's kind (-1 for none) and a trainer's (-1 for none).
constexpr uintptr_t kTarget = 0x38, kMemberCount = 0x438, kRequest = 0xAB0, kTrainer = 0xD08;
constexpr uintptr_t kMembers = 0x430, kMemberStride = 0x90;
// The director's ring of its last 16 waves: the newest's index, how many, the ring.
constexpr uintptr_t kRingIndex = 0x450, kRingCount = 0x454, kRing = 0x458;
// A member: the actor, his instruction holder (+0x50 instruction, +0x54 since), his role.
constexpr uintptr_t kMemberHolder = 8, kMemberRole = 0x10, kInstruction = 0x50, kSince = 0x54;
// A wave: its director, and an arrow wave's shooting role.
constexpr uintptr_t kWaveDirector = 0x28, kShootingRole = 0x6D4;
constexpr uintptr_t kClock = 0x149EDF4;  // int, 1/1440 s
constexpr int kMostMembers = 64;  // the mod's list holds this many
constexpr int kMostMelee = 4;     // the game's groups hold 4

// What the script passes: the actors and how many.
struct ListView {
    const uintptr_t* data;
    int32_t count;
    int32_t unused;
};
// The game's growable list, as +0xAF604A builds one. Its capacity is never passed, so it
// never grows, and its allocator is never used.
struct GameList {
    uintptr_t* data;
    int32_t count;
    int32_t unused;
    int32_t kind;      // 5, as the game's
    int32_t capacity;
    int32_t most;      // 0x7FFFFFFF, as the game's
    int32_t unused2;
    uint8_t allocator[16];
};
static_assert(sizeof(GameList) == 0x30);

using ChooseArchersFn = void (*)(uintptr_t director, GameList* out);
using SetArrowWaveFn = void (*)(uintptr_t director, const ListView* archers,
                                const ListView* melee);
using ChooseMeleeFn = void (*)(uintptr_t director, bool withOthers, int32_t trainer,
                               int32_t rule, GameList* out);
using GatherFn = void (*)(uintptr_t director, int32_t most, bool withOthers, int32_t trainer,
                          GameList* out);

uintptr_t g_base = 0;
bool g_tablesReady = false;  // the tables and their users are as expected
bool g_jumpReady = false;
bool g_ruleReady = false;    // the wave rule table and its users are as expected
SafetyHookInline g_hook;
SafetyHookInline g_arrowHook;  // the script's arrow waves get melee attackers too
std::atomic<bool> g_together{false};
std::atomic<bool> g_free{false};
std::atomic<bool> g_failed{false};  // the game grew the mod's list: never again

std::mutex g_lock;  // the tables, and what is written
bool g_written = false;
Settings g_now;

std::mutex g_gateLock;
Gate g_gate;
std::atomic<uint64_t> g_scriptWaves{0};  // melee waves the script asked for
std::atomic<uint64_t> g_otherWaves{0};   // and the game's own
std::atomic<uint64_t> g_mixed{0};        // made into arrow waves with melee attackers
std::atomic<uint64_t> g_arrowWaves{0};   // arrow waves the script asked for
std::atomic<uint64_t> g_filled{0};       // and given melee attackers
bool g_gatherReady = false;   // the candidate search and its list are as expected
bool g_attacksReady = false;  // the most-attacks table and its users are as expected
bool g_atOnceReady = false;   // and the at-once fields of the same records, and their users
bool g_gapsReady = false;     // each enemy's waits and their four readers
// Melee waves get up to this many attackers; 0 and 1 only log them, -1 (no file) neither.
std::atomic<int> g_crowd{-1};
std::atomic<uint64_t> g_waves{0};    // melee waves against Jin
std::atomic<uint64_t> g_crowded{0};  // and given more attackers
bool g_staggerReady = false;  // the arrow wave's slot, its caller and what the mod reads
std::atomic<int32_t> g_archerGap{0};    // clock ticks between archers; 0: the game's volleys
std::atomic<uint64_t> g_archerTurns{0};  // archers the slot let be told to shoot
std::atomic<uint64_t> g_archerHeld{0};   // updates in which it held one back
std::atomic<int32_t> g_archerLogged{INT32_MIN};  // the clock at the last line (a few a second)
// Melee in ranged waves: the hook, whether the file asks for it, and at once.
safetyhook::MidHook g_rangedHook;
std::atomic<bool> g_ranged{false};
std::atomic<int> g_rangedAtOnce{kDefaultAtOnce};
std::atomic<uint64_t> g_rangedTold{0};  // melee told to attack in a ranged wave
std::atomic<int> g_rangedLines{0};
// Why RangedState could not read a ranged wave's member (docs/ENEMY-AI.md section 3: bout 378
// 13:25:37 "not readable 348" in the game's own arrow waves), since the last wave line.
std::atomic<uint32_t> g_unreadDirector{0}, g_unreadMembers{0}, g_unreadFault{0};
std::atomic<int> g_unreadLines{0};
std::atomic<int> g_waveLines{0};  // "before this wave" lines, at most kMostWaveLines a run
constexpr int kMostWaveLines = 400;

bool Matches(const Code& code) {
    return std::memcmp(reinterpret_cast<const void*>(g_base + code.offset), code.bytes,
                       code.size) == 0;
}

// No C++ objects in the functions with __try: they must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

// The game's image is read-only there: open it, write, and close it again.
bool Write(uintptr_t address, const void* bytes, size_t size, bool code) {
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(address), size,
                        code ? PAGE_EXECUTE_READWRITE : PAGE_READWRITE, &old)) {
        return false;
    }
    std::memcpy(reinterpret_cast<void*>(address), bytes, size);
    DWORD ignored = 0;
    VirtualProtect(reinterpret_cast<void*>(address), size, old, &ignored);
    if (code) {
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(address), size);
    }
    return true;
}

// The game's or the raised tables, and the one-archer rule. Under g_lock.
bool WriteTables(bool on, const Settings& s) {
    float budget[kBudgets];
    float archers[kArcherCounts];
    if (on) {
        Budgets(kGameBudget, s.melee, budget);
        ArcherCounts(kGameArchers, s.archers, archers);
    } else {
        std::memcpy(budget, kGameBudget, sizeof(budget));
        std::memcpy(archers, kGameArchers, sizeof(archers));
    }
    bool ok = Write(g_base + kMeleeBudget, budget, sizeof(budget), false) &&
              Write(g_base + kArchers, archers, sizeof(archers), false);
    if (g_jumpReady) {
        const uint8_t jump = on ? kJmp : kJe;
        ok = Write(g_base + kOneArcher, &jump, 1, true) && ok;
    }
    return ok;
}

// The arrow wave's rule for the melee chooser: the melee wave's when archers are not
// counted. Under g_lock.
bool WriteRule(bool free) {
    if (!g_ruleReady) {
        return false;
    }
    const uint8_t rule = free ? kMeleeRule : kGameWaveRules[kArrowWave];
    return Write(g_base + kArrowRule, &rule, 1, true);
}

// The most attacks of a melee wave, `times` the game's (1: the game's own). Under g_lock.
bool WriteAttacks(float times) {
    if (!g_attacksReady) {
        return false;
    }
    bool ok = true;
    for (int d = 0; d < kDifficulties; ++d) {
        for (int r = 0; r < kAttackRecords; ++r) {
            const int32_t most = MostAttacks(kGameMostAttacks[d][r], times);
            ok = Write(g_base + MostAttacksAt(d, r), &most, sizeof(most), false) && ok;
        }
    }
    return ok;
}

// How many of a melee wave's attackers swing at once (1: the game's), how many close in,
// and the wave's gap after an attack, `often` times as short. Under g_lock.
bool WriteAtOnce(int atOnce, float often) {
    if (!g_atOnceReady) {
        return false;
    }
    bool ok = true;
    for (int d = 0; d < kDifficulties; ++d) {
        for (int r = 0; r < kAttackRecords; ++r) {
            const int32_t at = atOnce > kGameAtOnce ? atOnce : kGameAtOnce;
            const int32_t engaged = at > kGameAtOnce ? Engaged(kGameEngaged, at) : kGameEngaged;
            const float gap = Gap(kGameWaveGap[d][r], often);
            ok = Write(g_base + RecordAt(d, r, kRecordAtOnce), &at, sizeof(at), false) && ok;
            ok = Write(g_base + RecordAt(d, r, kRecordEngaged), &engaged, sizeof(engaged), false) &&
                 ok;
            ok = Write(g_base + RecordAt(d, r, kRecordGap), &gap, sizeof(gap), false) && ok;
        }
    }
    return ok;
}

// Each enemy's own waits between attacks, `often` times as short (1: the game's). Under g_lock.
bool WriteGaps(float often) {
    if (!g_gapsReady) {
        return false;
    }
    float gaps[kAttackGapCount];
    for (int i = 0; i < kAttackGapCount; ++i) {
        gaps[i] = Gap(kGameAttackGaps[i], often);
    }
    return Write(g_base + kAttackGaps, gaps, sizeof(gaps), false);
}

// The archers of `wave` (an arrow wave: the members of its director in the shooting role)
// other than `actor` into `others` (room for kMostMembers), his own instruction and when the
// wave ends at the latest. False when he is not one of them or anything cannot be read. No
// C++ objects here (__try).
bool ReadArchers(uintptr_t wave, uintptr_t actor, Archer* others, int* count, int32_t* mine,
                 int32_t* ends) {
    __try {
        const uintptr_t director = *reinterpret_cast<const uintptr_t*>(wave + kWaveDirector);
        if (director < 0x10000) {
            return false;
        }
        *ends = WaveEnds(*reinterpret_cast<const int32_t*>(wave + kWaveStart),
                         *reinterpret_cast<const float*>(wave + kWaveLongest));
        const int32_t role = *reinterpret_cast<const int32_t*>(wave + kShootingRole);
        const uintptr_t members = *reinterpret_cast<const uintptr_t*>(director + kMembers);
        const int32_t n = *reinterpret_cast<const int32_t*>(director + kMemberCount);
        if (members < 0x10000 || n < 1 || n > kMostMembers) {
            return false;
        }
        bool found = false;
        int kept = 0;
        for (int32_t i = 0; i < n; ++i) {
            const uintptr_t m = members + static_cast<uintptr_t>(i) * kMemberStride;
            const uintptr_t holder = *reinterpret_cast<const uintptr_t*>(m + kMemberHolder);
            if (holder < 0x10000 || *reinterpret_cast<const int32_t*>(m + kMemberRole) != role) {
                continue;
            }
            const Archer archer{*reinterpret_cast<const int32_t*>(holder + kInstruction),
                                *reinterpret_cast<const int32_t*>(holder + kSince)};
            if (*reinterpret_cast<const uintptr_t*>(m) == actor) {
                *mine = archer.instruction;
                found = true;
            } else {
                others[kept++] = archer;
            }
        }
        *count = kept;
        return found;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The arrow wave's "not before" slot (vtable +0x60), in place of +0x999890. +0xAF4050 calls
// it as (wave, out, actor) on the game's thread: every update for each archer of the wave not
// yet told to shoot, and from his brain before he draws. It writes the clock before which
// he may not be told; the game keeps the later of that and his brain's own cooldown.
int32_t* ArcherSlot(uintptr_t wave, int32_t* out, uintptr_t actor) {
    int32_t when = kNoLimit;
    const int32_t gap = g_archerGap.load(std::memory_order_relaxed);
    Archer others[kMostMembers];
    int count = 0;
    int32_t mine = -1, now = 0, ends = INT32_MAX;
    if (gap > 0 && ReadArchers(wave, actor, others, &count, &mine, &ends) &&
        ReadValue(g_base + kClock, &now)) {
        const Turn turn = ArcherTurn(mine, others, count, now, gap, ends);
        when = turn.notBefore;
        const bool decided = mine != kTold && mine != kDrawing && mine != kShot && mine != kOther;
        if (decided && now < when) {
            g_archerHeld.fetch_add(1, std::memory_order_relaxed);
        } else if (decided) {
            const uint64_t turns = g_archerTurns.fetch_add(1, std::memory_order_relaxed) + 1;
            int32_t logged = g_archerLogged.load(std::memory_order_relaxed);
            if (static_cast<int64_t>(now) - logged >= kTicks / 5 &&
                g_archerLogged.compare_exchange_strong(logged, now)) {
                const double ago = turn.drawing > 0
                                       ? (static_cast<double>(now) - turn.last) / kTicks
                                       : -1.0;
                Log("attackers: archer %llX may shoot (turn %llu, clock %.2f s): %d other(s) "
                    "told or drawing, the last %.2f s ago (gap %.2f s; -1: none)",
                    static_cast<unsigned long long>(actor & 0xFFFFFF),
                    static_cast<unsigned long long>(turns), static_cast<double>(now) / kTicks,
                    turn.drawing, ago, static_cast<double>(gap) / kTicks);
            }
        }
    }
    *out = when;
    return out;
}

// Puts the mod's function in the arrow wave's slot, or the game's back, only over the one it
// expects there. Under g_lock.
bool WriteArcherSlot(bool mod) {
    if (!g_staggerReady) {
        return false;
    }
    const uintptr_t slot = g_base + kArrowWaveVtable + kNotBeforeSlot;
    const auto game = static_cast<LONG64>(g_base + kNoWaveLimit);
    const auto ours = static_cast<LONG64>(reinterpret_cast<uintptr_t>(&ArcherSlot));
    const LONG64 want = mod ? ours : game;
    const LONG64 expect = mod ? game : ours;
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(slot), sizeof(LONG64), PAGE_READWRITE, &old)) {
        return false;
    }
    const LONG64 was =
        InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(slot), want, expect);
    DWORD ignored = 0;
    VirtualProtect(reinterpret_cast<void*>(slot), sizeof(LONG64), old, &ignored);
    return was == expect || was == want;
}

// The other role-0 members of the director told to attack or in an attack, and whether the
// ranged wave's own check (+0xAF4050, as +0xCCE8D2 calls it) lets this one attack now. False
// when anything cannot be read. No C++ objects here (__try).
using NotBeforeFn = int32_t* (*)(uintptr_t director, int32_t* out, uintptr_t actor);
using SetInstructionFn = void (*)(uintptr_t holder, int32_t instruction);
bool RangedState(uintptr_t wave, uintptr_t holder, uintptr_t actor, int* busy, bool* ready) {
    __try {
        const uintptr_t director = *reinterpret_cast<const uintptr_t*>(wave + kWaveDirector);
        if (director < 0x10000) {
            g_unreadDirector.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        const uintptr_t members = *reinterpret_cast<const uintptr_t*>(director + kMembers);
        const int32_t n = *reinterpret_cast<const int32_t*>(director + kMemberCount);
        if (members < 0x10000 || n < 1 || n > kMostMembers) {
            g_unreadMembers.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        int count = 0;
        for (int32_t i = 0; i < n; ++i) {
            const uintptr_t m = members + static_cast<uintptr_t>(i) * kMemberStride;
            const uintptr_t h = *reinterpret_cast<const uintptr_t*>(m + kMemberHolder);
            if (h < 0x10000 || h == holder ||
                *reinterpret_cast<const int32_t*>(m + kMemberRole) != 0) {
                continue;
            }
            const int32_t told = *reinterpret_cast<const int32_t*>(h + kInstruction);
            count += told == kTold || told == kDrawing;
        }
        *busy = count;
        int32_t out = 0;
        const int32_t now = *reinterpret_cast<const int32_t*>(g_base + kClock);
        const int32_t* when =
            reinterpret_cast<NotBeforeFn>(g_base + kNotBeforeAt)(director, &out, actor);
        *ready = when && now >= *when;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_unreadFault.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
}

// Before each new wave: why melee in ranged waves could not read members since the last one,
// when any failed (logging only; at most 200 lines a run).
void NoteUnread() {
    const uint32_t d = g_unreadDirector.exchange(0, std::memory_order_relaxed);
    const uint32_t m = g_unreadMembers.exchange(0, std::memory_order_relaxed);
    const uint32_t f = g_unreadFault.exchange(0, std::memory_order_relaxed);
    if (d + m + f == 0 || g_unreadLines.fetch_add(1, std::memory_order_relaxed) >= 200) {
        return;
    }
    Log("attackers: melee in ranged waves: not readable since the last wave: %u no director at the "
        "wave's +0x28, %u its members not sensible, %u a fault (the members or the not-before call): "
        "those melee were left to the game (instruction 0)",
        d, m, f);
}

bool SetInstruction(uintptr_t holder, int32_t instruction) {
    __try {
        reinterpret_cast<SetInstructionFn>(g_base + kSetInstructionAt)(holder, instruction);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// At +0xCCE87B in the ranged waves' loop (r15 the wave, rsi his entry's role, r14 his
// holder, r9 the actor, r10d his instruction). A melee attacker (role 0) of a wave whose
// shooting role is another is told here as a melee wave would, and the game's instruction 0
// is skipped (rip to the next member). Everyone else goes on as the game has it.
void OnRangedMember(SafetyHookContext& ctx) {
    int32_t role = -1, shooting = 0;
    if (!ReadValue(ctx.rsi, &role) || !ReadValue(ctx.r15 + kShootingRole, &shooting) ||
        shooting == 0 || ctx.r14 < 0x10000) {
        return;
    }
    // The brute who presses (BrutePress.h), whatever role this wave has for him: an attack picked,
    // as a melee wave picks one, then told as its attackers are. One whose attack is just ending
    // (5) is left to it, as the melee wave leaves him.
    const bool pressed = role != shooting && brutepress::PickInRangedWave(ctx.r9, ctx.r14);
    if (pressed && static_cast<int32_t>(ctx.r10) == kShot) {
        ctx.rip = g_base + kRangedNext;
        return;
    }
    if (!pressed && (role != 0 || !g_ranged.load(std::memory_order_relaxed))) {
        return;
    }
    int busy = 0;
    bool ready = false;
    if (!RangedState(ctx.r15, ctx.r14, ctx.r9, &busy, &ready)) {
        brutepress::CountRanged(brutepress::Ranged::Unreadable);
        return;
    }
    const int32_t told = static_cast<int32_t>(ctx.r10);
    const int32_t order =
        RangedOrder(told, busy, g_rangedAtOnce.load(std::memory_order_relaxed), ready);
    if (order >= 0 && !SetInstruction(ctx.r14, order)) {
        brutepress::CountRanged(brutepress::Ranged::Unreadable);
        return;  // the game's own path then
    }
    brutepress::CountRanged(order == kTold      ? brutepress::Ranged::Attack
                            : order == kCloseIn ? brutepress::Ranged::CloseIn
                                                : brutepress::Ranged::Left);
    if (order == kTold) {
        const uint64_t n = g_rangedTold.fetch_add(1, std::memory_order_relaxed) + 1;
        if (g_rangedLines.fetch_add(1, std::memory_order_relaxed) < 60) {
            uintptr_t vt = 0;
            ReadValue(ctx.r15, &vt);
            Log("attackers: melee %llX told to attack during a %s wave (shooting role %d; %d "
                "other(s) attacking; %llu so far)",
                static_cast<unsigned long long>(ctx.r9 & 0xFFFFFF),
                vt == g_base + kArrowWaveVtable     ? "arrow"
                : vt == g_base + kSpecialWaveVtable ? "special ranged"
                                                    : "ranged",
                shooting, busy, static_cast<unsigned long long>(n));
        }
    }
    ctx.rip = g_base + kRangedNext;
}

// The director fights Jin with no request of its own and no trainer.
bool Ordinary(uintptr_t director, int32_t* members) {
    uintptr_t target = 0, hero = 0;
    int32_t request = 0, trainer = 0;
    return ReadValue(director + kTarget, &target) && ReadValue(g_base + kLocalHero, &hero) &&
           hero && target == hero && ReadValue(director + kRequest, &request) &&
           request == -1 && ReadValue(director + kTrainer, &trainer) && trainer == -1 &&
           ReadValue(director + kMemberCount, members) && *members >= 1 &&
           *members <= kMostMembers;
}

void CallSetArrowWave(uintptr_t director, const ListView* archers, const ListView* melee) {
    if (g_arrowHook) {
        g_arrowHook.call<void>(director, archers, melee);
    } else {
        reinterpret_cast<SetArrowWaveFn>(g_base + kSetArrowWave)(director, archers, melee);
    }
}

// The director's state that allows a mixed wave: it fights Jin, the script's ordinary
// melee wave (no pending request of its own, no trainer), and not too many members.
bool Allowed(uintptr_t director, const ListView* melee, uintptr_t* meleeActors,
             int32_t* meleeCount, int32_t* members) {
    uintptr_t data = 0;
    int32_t count = 0;
    if (!ReadValue(reinterpret_cast<uintptr_t>(melee), &data) ||
        !ReadValue(reinterpret_cast<uintptr_t>(melee) + 8, &count) || count < 1 ||
        count > kMostCrowd || !Read(data, meleeActors, count * sizeof(uintptr_t)) ||
        !Ordinary(director, members)) {
        return false;
    }
    *meleeCount = count;
    return true;
}

// Makes the script's melee wave the game's own arrow wave with the same melee attackers,
// and the archers that the game chooses. False to leave it a melee wave.
bool Together(uintptr_t director, const ListView* melee, uintptr_t from) {
    const bool script = from == kScriptReturn1 || from == kScriptReturn2;
    (script ? g_scriptWaves : g_otherWaves).fetch_add(1, std::memory_order_relaxed);
    if (!script || !g_together.load(std::memory_order_relaxed) ||
        g_failed.load(std::memory_order_relaxed)) {
        return false;
    }
    uintptr_t meleeActors[kMostCrowd] = {};
    int32_t meleeCount = 0, members = 0;
    if (!Allowed(director, melee, meleeActors, &meleeCount, &members)) {
        return false;
    }
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard guard(g_gateLock);
        if (!g_gate.May(director, now)) {
            return false;
        }
    }
    uintptr_t archers[kMostMembers] = {};
    GameList out{archers, 0, 0, 5, kMostMembers, 0x7FFFFFFF, 0, {}};
    reinterpret_cast<ChooseArchersFn>(g_base + kChooseArchers)(director, &out);
    if (out.data != archers || out.count < 0 || out.count > kMostMembers) {
        // Not expected (members <= capacity). The game's buffer is left to it: a small leak.
        g_failed.store(true);
        Log("attackers: the archer list grew (%d); archers with melee OFF until a restart",
            out.count);
        return false;
    }
    const int chosen = out.count;
    const int n = RemoveShared(archers, chosen, meleeActors, meleeCount);
    if (n == 0) {
        return false;
    }
    const ListView view{archers, n, 0};
    CallSetArrowWave(director, &view, melee);
    {
        std::lock_guard guard(g_gateLock);
        g_gate.Mixed(director, now);
    }
    const uint64_t mixed = g_mixed.fetch_add(1, std::memory_order_relaxed) + 1;
    Log("attackers: archers join: wave %llu: %d archer(s) shoot while %d attack (of %d; %d chosen; "
        "script melee waves %llu, the game's own %llu)",
        static_cast<unsigned long long>(mixed), n, meleeCount, members, chosen,
        static_cast<unsigned long long>(g_scriptWaves.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_otherWaves.load(std::memory_order_relaxed)));
    return true;
}

// The nearest melee members that the game's chooser would choose from, into `out` (room
// for kMostMembers). -1 if the game made the list longer (not expected): crowds stop.
int Gather(uintptr_t director, uintptr_t* out) {
    GameList list{out, 0, 0, 5, kMostMembers, 0x7FFFFFFF, 0, {}};
    reinterpret_cast<GatherFn>(g_base + kGather)(director, kMostCrowd, true, -1, &list);
    if (list.data != out || list.count < 0 || list.count > kMostMembers) {
        g_crowd.store(-1);
        Log("attackers: the candidate list grew (%d); crowds OFF until the file changes",
            list.count);
        return -1;
    }
    return list.count;
}

// A melee wave against Jin with fewer attackers than the crowd gets the nearest others
// too. `crowd` has room for kMostCrowd. False to leave the list as it is.
bool Crowd(uintptr_t director, const ListView* melee, uintptr_t from, uintptr_t* crowd,
           ListView* view) {
    const int want = g_crowd.load(std::memory_order_relaxed);
    if (want < 0 || !g_gatherReady || g_failed.load(std::memory_order_relaxed)) {
        return false;  // the file is not there
    }
    uintptr_t data = 0;
    int32_t count = -1, members = 0;
    if (!ReadValue(reinterpret_cast<uintptr_t>(melee), &data) ||
        !ReadValue(reinterpret_cast<uintptr_t>(melee) + 8, &count) || count < 0 ||
        count > kMostCrowd || !Ordinary(director, &members)) {
        return false;
    }
    const uint64_t wave = g_waves.fetch_add(1, std::memory_order_relaxed) + 1;
    const char* by = from == kScriptReturn1 || from == kScriptReturn2 ? "script" : "game";
    const void* who = reinterpret_cast<const void*>(director);
    if (count == 0 || want < 2 || count >= want) {
        Log("attackers: melee wave %llu (the %s's): %d attack, left as given (crowd %d; %d "
            "members; director %p)",
            static_cast<unsigned long long>(wave), by, count, want, members, who);
        return false;
    }
    if (!Read(data, crowd, count * sizeof(uintptr_t))) {
        return false;
    }
    uintptr_t nearby[kMostMembers] = {};
    const int n = Gather(director, nearby);
    if (n < 0) {
        return false;
    }
    const int total = TopUp(crowd, count, kMostCrowd, nearby, n, want);
    Log("attackers: melee wave %llu (the %s's): %d attack at once, %d given and %d added of "
        "%d near enough (crowd %d; %d members; director %p)",
        static_cast<unsigned long long>(wave), by, total, count, total - count, n, want,
        members, who);
    if (total == count) {
        return false;
    }
    *view = ListView{crowd, total, 0};
    g_crowded.fetch_add(1, std::memory_order_relaxed);
    return true;
}

// The director's newest wave, if it is a melee wave against Jin: its state, and how its
// members stood (role 0 its attackers, role 2 waiting; instruction 3 told to attack, 4 in an
// attack). False when it is not, or anything cannot be read. No C++ objects here (__try).
struct Standing {
    int members, attackers, waiting, told, swinging;
};
bool ReadWaveBefore(uintptr_t director, WaveState* w, Standing* s) {
    __try {
        const uintptr_t hero = *reinterpret_cast<const uintptr_t*>(g_base + kLocalHero);
        const uintptr_t target = *reinterpret_cast<const uintptr_t*>(director + kTarget);
        if (!hero || target != hero) {
            return false;
        }
        const int32_t count = *reinterpret_cast<const int32_t*>(director + kRingCount);
        const int32_t index = *reinterpret_cast<const int32_t*>(director + kRingIndex);
        if (count < 1) {
            return false;
        }
        const uintptr_t wave =
            *reinterpret_cast<const uintptr_t*>(director + kRing + (index & 15) * 8);
        if (wave < 0x10000 ||
            *reinterpret_cast<const uintptr_t*>(wave) != g_base + kMeleeWaveVtable) {
            return false;
        }
        w->now = *reinterpret_cast<const int32_t*>(g_base + kClock);
        w->start = *reinterpret_cast<const int32_t*>(wave + kWaveStart);
        w->first = *reinterpret_cast<const int32_t*>(wave + kWaveFirst);
        w->last = *reinterpret_cast<const int32_t*>(wave + kWaveLast);
        w->attacks = *reinterpret_cast<const int32_t*>(wave + kWaveAttacks);
        w->most = *reinterpret_cast<const int32_t*>(wave + kWaveMost);
        w->mercyIndex = *reinterpret_cast<const int32_t*>(wave + kWaveMercyIndex);
        std::memcpy(w->times, reinterpret_cast<const void*>(wave + kWaveTimes), sizeof(w->times));
        std::memcpy(w->mercy, reinterpret_cast<const void*>(wave + kWaveMercy), sizeof(w->mercy));
        const float most = *reinterpret_cast<const float*>(hero + kMostHealth);
        const float health = *reinterpret_cast<const float*>(hero + kHealth);
        w->health = most > 0.0f && std::isfinite(health) ? health / most : -1.0f;
        *s = Standing{};
        const uintptr_t members = *reinterpret_cast<const uintptr_t*>(director + kMembers);
        const int32_t n = *reinterpret_cast<const int32_t*>(director + kMemberCount);
        if (members < 0x10000 || n < 0 || n > kMostMembers) {
            return false;
        }
        s->members = n;
        for (int32_t i = 0; i < n; ++i) {
            const uintptr_t m = members + static_cast<uintptr_t>(i) * kMemberStride;
            const int32_t role = *reinterpret_cast<const int32_t*>(m + kMemberRole);
            s->attackers += role == 0;
            s->waiting += role == 2;
            const uintptr_t holder = *reinterpret_cast<const uintptr_t*>(m + kMemberHolder);
            if (holder >= 0x10000) {
                const int32_t told = *reinterpret_cast<const int32_t*>(holder + kInstruction);
                s->told += told == kTold;
                s->swinging += told == kDrawing;
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// One line for each new wave against Jin: how the melee wave it replaces stood. The release
// runs with no trace switch, so this is what a player's log says about waiting enemies.
void NoteWaveBefore(uintptr_t director, bool arrow) {
    if (g_waveLines.load(std::memory_order_relaxed) >= kMostWaveLines) {
        return;
    }
    WaveState w;
    Standing s{};
    if (!ReadWaveBefore(director, &w, &s)) {
        return;
    }
    if (g_waveLines.fetch_add(1, std::memory_order_relaxed) >= kMostWaveLines) {
        return;
    }
    char why[200];
    EndText(WhyEnded(w), why, sizeof(why));
    const double ago = w.last == kNoLimit ? -1.0 : Seconds(w.last, w.now);
    Log("attackers: before this %s wave (director %p), the melee wave ran %.1f s: %d of %d "
        "attacks, the last %.1f s ago (-1: none); Jin's health %.0f%% (mercy under %.0f%%); "
        "it %s. Of %d members %d were its attackers (%d told to attack, %d in an attack) and "
        "%d waited (role 2)",
        arrow ? "arrow" : "melee", reinterpret_cast<const void*>(director),
        Seconds(w.start, w.now), w.attacks, w.most, ago, w.health * 100.0f,
        w.mercyIndex > 0 ? w.mercy[w.mercyIndex < 2 ? w.mercyIndex : 2] * 100.0f : 0.0f, why,
        s.members, s.attackers, s.told, s.swinging, s.waiting);
}

void OnSetMeleeWave(uintptr_t director, const ListView* melee) {
    const uintptr_t from = reinterpret_cast<uintptr_t>(_ReturnAddress()) - g_base;
    NoteWaveBefore(director, false);
    NoteUnread();
    int32_t given = -1;
    ReadValue(reinterpret_cast<uintptr_t>(melee) + 8, &given);
    wavetrace::OnWave(false, director, from, given, 0);
    debugtools::NoteDirector(director);  // enemy_census.txt, jin_states.txt, miss_mark.txt
    uintptr_t crowd[kMostCrowd] = {};
    ListView view{};
    const ListView* list = Crowd(director, melee, from, crowd, &view) ? &view : melee;
    if (!Together(director, list, from)) {
        g_hook.call<void>(director, list);
    }
}

// The script's arrow wave without melee attackers holds every melee enemy back (role 2,
// wait) while the archers shoot. Archers not counted: the game's melee chooser picks the
// melee attackers too, as for a melee wave, and they attack while the archers shoot.
// False to leave the wave as the script asked.
bool Fill(uintptr_t director, const ListView* archers, const ListView* melee, uintptr_t from) {
    if (from != kArrowReturn1 && from != kArrowReturn2) {
        return false;  // the game's own arrow waves, and the mod's
    }
    g_arrowWaves.fetch_add(1, std::memory_order_relaxed);
    if (!g_free.load(std::memory_order_relaxed) || g_failed.load(std::memory_order_relaxed)) {
        return false;
    }
    uintptr_t archerData = 0;
    int32_t meleeCount = -1, archerCount = -1, members = 0;
    if (!ReadValue(reinterpret_cast<uintptr_t>(melee) + 8, &meleeCount) || meleeCount != 0 ||
        !ReadValue(reinterpret_cast<uintptr_t>(archers), &archerData) ||
        !ReadValue(reinterpret_cast<uintptr_t>(archers) + 8, &archerCount) ||
        archerCount < 1 || archerCount > kMostMembers || !Ordinary(director, &members)) {
        return false;
    }
    uintptr_t shooting[kMostMembers] = {};
    if (!Read(archerData, shooting, archerCount * sizeof(uintptr_t))) {
        return false;
    }
    uintptr_t chosen[kMostMembers] = {};
    GameList out{chosen, 0, 0, 5, kMostMembers, 0x7FFFFFFF, 0, {}};
    reinterpret_cast<ChooseMeleeFn>(g_base + kChooseMelee)(director, true, -1, -1, &out);
    if (out.data != chosen || out.count < 0 || out.count > kMostMembers) {
        g_failed.store(true);
        Log("attackers: the melee list grew (%d); archers not counted OFF until a restart",
            out.count);
        return false;
    }
    int picked = out.count;
    // Crowds: the nearest others too, as for a melee wave.
    const int want = g_crowd.load(std::memory_order_relaxed);
    if (want >= 2 && picked < want && g_gatherReady) {
        uintptr_t nearby[kMostMembers] = {};
        const int found = Gather(director, nearby);
        if (found > 0) {
            picked = TopUp(chosen, picked, kMostCrowd, nearby, found, want);
        }
    }
    const int n = RemoveShared(chosen, picked, shooting, archerCount);
    if (n == 0) {
        return false;
    }
    const ListView view{chosen, n, 0};
    g_arrowHook.call<void>(director, archers, &view);
    const uint64_t filled = g_filled.fetch_add(1, std::memory_order_relaxed) + 1;
    Log("attackers: archer wave %llu: %d archer(s) shoot and %d melee attack too, archers "
        "not counted (of %d; script arrow waves %llu)",
        static_cast<unsigned long long>(filled), archerCount, n, members,
        static_cast<unsigned long long>(g_arrowWaves.load(std::memory_order_relaxed)));
    return true;
}

void OnSetArrowWave(uintptr_t director, const ListView* archers, const ListView* melee) {
    const uintptr_t from = reinterpret_cast<uintptr_t>(_ReturnAddress()) - g_base;
    int32_t meleeCount = -1, archerCount = -1;
    if (melee) {
        ReadValue(reinterpret_cast<uintptr_t>(melee) + 8, &meleeCount);
    }
    if (archers) {
        ReadValue(reinterpret_cast<uintptr_t>(archers) + 8, &archerCount);
    }
    NoteWaveBefore(director, true);
    NoteUnread();
    wavetrace::OnWave(true, director, from, meleeCount, archerCount);
    debugtools::NoteDirector(director);
    if (!Fill(director, archers, melee, from)) {
        g_arrowHook.call<void>(director, archers, melee);
    }
}

}  // namespace

bool RescueWave(uintptr_t director, const uintptr_t* actors, int count) {
    if (!g_hook || !actors || count < 1 || count > kMostCrowd) {
        return false;
    }
    const ListView view{actors, count, 0};
    OnSetMeleeWave(director, &view);
    return true;
}

void Install(uintptr_t base) {
    g_base = base;
    wavetrace::Install(base);
    // The tables are only written if they and every place that reads them are as expected.
    const bool tables =
        Matches(Bytes(0xAE9212, kBudgetUse)) && Matches(Bytes(0xAEC06A, kCostUse)) &&
        Matches(Bytes(0xAE9E1B, kArcherUse)) && Matches(Bytes(0xAE9E35, kArcherUse2)) &&
        std::memcmp(reinterpret_cast<const void*>(base + kMeleeBudget), kGameBudget,
                    sizeof(kGameBudget)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(base + kArchers), kGameArchers,
                    sizeof(kGameArchers)) == 0;
    g_tablesReady = tables;
    g_jumpReady = tables && Matches(Bytes(kOneArcherCodeAt, kOneArcherCode));
    const bool hook = Matches(Bytes(kSetMeleeWave, kSetMeleeWaveCode)) &&
                      Matches(Bytes(kSetArrowWave, kSetArrowWaveCode)) &&
                      Matches(Bytes(kChooseArchers, kChooseArchersCode)) &&
                      Matches(Bytes(0xAE9816, kGrowForMembers)) &&
                      Matches(Bytes(0xAE9826, kGrowCheck)) &&
                      Matches(Bytes(0xAE7DD8, kPickGrow)) &&
                      Matches(Bytes(0xAE8124, kPickPush)) &&
                      Matches(Bytes(0xCF5C01, kScriptCall1)) &&
                      Matches(Bytes(0xCF5C19, kScriptCall2)) && g_jumpReady;
    // Archers not counted: the rule table, the code that reads it and what the rule changes.
    g_ruleReady = Matches(Bytes(kRuleCodeAt, kRuleCode)) &&
                  Matches(Bytes(kRuleTargetsAt, kRuleTargets)) &&
                  std::memcmp(reinterpret_cast<const void*>(base + kWaveRules), kGameWaveRules,
                              sizeof(kGameWaveRules)) == 0 &&
                  Matches(Bytes(0xAEBCB7, kRuleScore)) && Matches(Bytes(0xAE9396, kRuleKeep));
    // The script's arrow waves: the melee chooser and the places that could grow its list.
    const bool arrows = Matches(Bytes(kSetArrowWave, kSetArrowWaveCode)) &&
                        Matches(Bytes(kChooseMelee, kChooseMeleeCode)) &&
                        Matches(Bytes(0xAE94AE, kMeleeAppend)) &&
                        Matches(Bytes(0xA3FFCF, kAppendGrow)) &&
                        Matches(Bytes(0xCE8099, kArrowCall1)) &&
                        Matches(Bytes(0xCE80B4, kArrowCall2));
    // Crowds: the candidate search and the places that could grow its list.
    g_gatherReady = Matches(Bytes(kGather, kGatherCode)) &&
                    Matches(Bytes(0xAEA2E7, kGatherCall)) &&
                    Matches(Bytes(0xAEC361, kGatherGrow1)) &&
                    Matches(Bytes(0xAEC856, kGatherGrow2)) &&
                    Matches(Bytes(0xAEA3E4, kGatherGrow3)) &&
                    Matches(Bytes(0xAE93AE, kKeepFour));
    // The most attacks: every record, the pointers to them (3 records each) and the users.
    bool attacks = Matches(Bytes(0xCC75C6, kMostAttacksCheck)) &&
                   Matches(Bytes(0xAF30B4, kMostAttacksUse));
    for (int d = 0; d < kDifficulties && attacks; ++d) {
        uintptr_t records = 0;
        int32_t count = 0;
        attacks = ReadValue(base + kMostAttacksPointers + 16 * d, &records) &&
                  ReadValue(base + kMostAttacksPointers + 16 * d + 8, &count) &&
                  records == base + kMostAttacks + d * kDifficultyStride &&
                  count == kAttackRecords;
        for (int r = 0; r < kAttackRecords && attacks; ++r) {
            int32_t most = 0;
            attacks = ReadValue(base + MostAttacksAt(d, r), &most) &&
                      most == kGameMostAttacks[d][r];
        }
    }
    g_attacksReady = attacks;
    // At once: the same records' other fields as the game has them, and every user.
    bool atOnce = attacks && Matches(Bytes(0xCD3695, kRecordCopy)) &&
                  Matches(Bytes(0xCCD40D, kAtOnceCheck)) &&
                  Matches(Bytes(0xCCD4AF, kEngagedCheck)) && Matches(Bytes(0xCCD441, kWaveGapUse));
    for (int d = 0; d < kDifficulties && atOnce; ++d) {
        for (int r = 0; r < kAttackRecords && atOnce; ++r) {
            int32_t at = 0, engaged = 0;
            float gap = -1.0f;
            atOnce = ReadValue(base + RecordAt(d, r, kRecordAtOnce), &at) && at == kGameAtOnce &&
                     ReadValue(base + RecordAt(d, r, kRecordEngaged), &engaged) &&
                     engaged == kGameEngaged && ReadValue(base + RecordAt(d, r, kRecordGap), &gap) &&
                     gap == kGameWaveGap[d][r];
        }
    }
    g_atOnceReady = atOnce;
    g_gapsReady = Matches(Bytes(0xA79B0C, kGapUse1)) && Matches(Bytes(0xA79C16, kGapUse2)) &&
                  Matches(Bytes(0xA85EA0, kGapUse3)) && Matches(Bytes(0xA85F6C, kGapUse4)) &&
                  std::memcmp(reinterpret_cast<const void*>(base + kAttackGaps), kGameAttackGaps,
                              sizeof(kGameAttackGaps)) == 0;
    // Archers one after another: the arrow wave's vtable (its update, slot and shot report),
    // the slot's game function and its caller, the order to shoot and what the mod reads.
    {
        const uintptr_t vtable = base + kArrowWaveVtable;
        uintptr_t update = 0, slot = 0, shot = 0, done = 0;
        g_staggerReady = Matches(Bytes(kNoWaveLimit, kNoWaveLimitCode)) &&
                         Matches(Bytes(kArrowDone, kArrowEnd)) &&
                         ReadValue(vtable + 0x50, &done) && done == base + kArrowDone &&
                         Matches(Bytes(0xAF40C5, kNotBeforeCall)) &&
                         Matches(Bytes(0xCCE8D2, kArrowOrder)) &&
                         Matches(Bytes(0xCCE868, kArrowRole)) &&
                         Matches(Bytes(0xCCE645, kArrowMembers)) &&
                         instrhook::CodeAsExpected(base) &&
                         Matches(Bytes(0xA873E8, kBrainDraws)) &&
                         Matches(Bytes(0xCC380E, kArrowVtableUse)) &&
                         ReadValue(vtable + 0x48, &update) && update == base + kArrowUpdate &&
                         ReadValue(vtable + kNotBeforeSlot, &slot) &&
                         slot == base + kNoWaveLimit && ReadValue(vtable + 0x88, &shot) &&
                         shot == base + kArrowShot;
    }
    // Melee in ranged waves: the loop's role check, its end, the order it gives a shooter,
    // and both ranged vtables' update.
    {
        uintptr_t arrowUpdate = 0, specialUpdate = 0;
        const bool ranged = Matches(Bytes(0xCCE868, kArrowRole)) &&
                            Matches(Bytes(kRangedTailAt, kRangedTail)) &&
                            Matches(Bytes(0xCCE8D2, kArrowOrder)) &&
                            instrhook::CodeAsExpected(base) &&
                            ReadValue(base + kArrowWaveVtable + 0x48, &arrowUpdate) &&
                            arrowUpdate == base + kArrowUpdate &&
                            ReadValue(base + kSpecialWaveVtable + 0x48, &specialUpdate) &&
                            specialUpdate == base + kArrowUpdate;
        if (ranged) {
            g_rangedHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kRangedRoleAt),
                                                  &OnRangedMember);
        }
    }
    if (arrows) {
        g_arrowHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kSetArrowWave),
                                                reinterpret_cast<void*>(&OnSetArrowWave));
    }
    if (hook) {
        g_hook = safetyhook::create_inline(reinterpret_cast<void*>(base + kSetMeleeWave),
                                           reinterpret_cast<void*>(&OnSetMeleeWave));
    }
    Log("attackers: tables %s, one-archer rule %s, archers with melee %s, archers not "
        "counted: wave rule %s, arrow waves %s (more_attackers.txt turns them on)",
        tables ? "ready" : "NOT ready (not as expected)", g_jumpReady ? "ready" : "NOT ready",
        g_hook ? "ready" : "NOT ready", g_ruleReady ? "ready" : "NOT ready",
        g_arrowHook ? "ready" : "NOT ready");
    Log("attackers: melee in ranged waves %s", g_rangedHook ? "ready" : "NOT ready (not as expected)");
    Log("attackers: crowds %s, most attacks a wave %s, at once %s, each enemy's waits %s, "
        "archers one after another %s",
        g_gatherReady && g_hook ? "ready" : "NOT ready",
        g_attacksReady ? "ready" : "NOT ready (not as expected)",
        g_atOnceReady ? "ready" : "NOT ready (not as expected)",
        g_gapsReady ? "ready" : "NOT ready (not as expected)",
        g_staggerReady ? "ready" : "NOT ready (not as expected)");
    brutepress::Install(base);
    // The rescue's hooks patch code checked above (+0xCCD40D): after the checks.
    rescue::Install(base, static_cast<bool>(g_hook));
}

void Remove() {
    rescue::Remove();
    wavetrace::Remove();
    g_together.store(false);
    g_free.store(false);
    g_crowd.store(-1);
    g_ranged.store(false);
    g_rangedHook = {};
    g_hook = {};
    g_arrowHook = {};
    std::lock_guard guard(g_lock);
    if (g_written && g_tablesReady && WriteTables(false, {})) {
        g_written = false;
    }
    if (g_ruleReady) {
        WriteRule(false);
    }
    if (g_attacksReady) {
        WriteAttacks(1.0f);
    }
    WriteAtOnce(kGameAtOnce, 1.0f);
    WriteGaps(1.0f);
    WriteArcherSlot(false);
    g_archerGap.store(0);
}

void Set(bool on, const Settings& settings) {
    std::lock_guard guard(g_lock);
    const bool together = on && settings.together && static_cast<bool>(g_hook);
    const bool free = on && settings.free;
    const bool changed = on != g_written ||
                         (on && (settings.melee != g_now.melee ||
                                 settings.archers != g_now.archers ||
                                 settings.together != g_now.together ||
                                 settings.free != g_now.free ||
                                 settings.crowd != g_now.crowd ||
                                 settings.attacks != g_now.attacks ||
                                 settings.atOnce != g_now.atOnce ||
                                 settings.often != g_now.often ||
                                 settings.archerGap != g_now.archerGap ||
                                 settings.ranged != g_now.ranged));
    if (!changed) {
        return;
    }
    // Archers one after another: the gap first, then the slot (the slot reads the gap).
    const int32_t archerGap = on ? GapTicks(settings.archerGap) : 0;
    if (archerGap > 0) {
        g_archerGap.store(archerGap);
    }
    const bool slotWritten = WriteArcherSlot(archerGap > 0);
    if (archerGap <= 0) {
        g_archerGap.store(0);
    }
    if (g_staggerReady && !slotWritten) {
        Log("attackers: writing the arrow wave's slot FAILED (it holds something else)");
    }
    const bool attacksWritten = WriteAttacks(on ? settings.attacks : 1.0f);
    if (g_attacksReady && !attacksWritten) {
        Log("attackers: writing the most attacks FAILED");
    }
    const bool atOnceWritten =
        WriteAtOnce(on ? settings.atOnce : kGameAtOnce, on ? settings.often : 1.0f);
    if (g_atOnceReady && !atOnceWritten) {
        Log("attackers: writing the attackers at once FAILED");
    }
    const bool gapsWritten = WriteGaps(on ? settings.often : 1.0f);
    if (g_gapsReady && !gapsWritten) {
        Log("attackers: writing each enemy's waits FAILED");
    }
    g_crowd.store(on && g_gatherReady && g_hook ? settings.crowd : -1);
    if (g_tablesReady) {
        if (!WriteTables(on, settings)) {
            Log("attackers: writing the tables FAILED");
        }
    }
    const bool ruleWritten = WriteRule(free);
    if (g_ruleReady && !ruleWritten) {
        Log("attackers: writing the wave rule FAILED");
    }
    g_together.store(together);
    g_free.store(free && static_cast<bool>(g_arrowHook));
    g_rangedAtOnce.store(settings.atOnce > kGameAtOnce ? settings.atOnce : kGameAtOnce);
    g_ranged.store(on && settings.ranged && static_cast<bool>(g_rangedHook));
    g_written = on;
    g_now = settings;
    if (!on) {
        Log("attackers: off, the game's own tables are back (%llu mixed waves, %llu archer "
            "waves with melee, %llu of %llu melee waves crowded, %llu archer turns, held back "
            "in %llu updates)",
            static_cast<unsigned long long>(g_mixed.load()),
            static_cast<unsigned long long>(g_filled.load()),
            static_cast<unsigned long long>(g_crowded.load()),
            static_cast<unsigned long long>(g_waves.load()),
            static_cast<unsigned long long>(g_archerTurns.load()),
            static_cast<unsigned long long>(g_archerHeld.load()));
        return;
    }
    Log("attackers: archers one after another %s: an arrow wave's archer is told to shoot only "
        "%.2f s after the last one was told or began to draw, not while one told has not "
        "begun, and none new in the wave's last 2 s (the game: all at once, a volley)%s",
        !g_staggerReady ? "NOT ready" : (archerGap > 0 ? "ON" : "off"),
        static_cast<double>(archerGap) / kTicks,
        g_staggerReady && archerGap > 0 && !slotWritten ? " NOT written" : "");
    const char* crowd = !(g_gatherReady && g_hook) ? "NOT ready"
                        : settings.crowd >= 2      ? "ON"
                                                   : "off (melee waves only logged)";
    Log("attackers: crowds %s: a melee wave against Jin gets up to %d attackers (the game "
        "gives 1 to 4, the script often 1); most attacks a wave x%.2f (difficulty 1: %d %d %d "
        "becomes %d %d %d)%s",
        crowd, settings.crowd, settings.attacks, kGameMostAttacks[1][0],
        kGameMostAttacks[1][1], kGameMostAttacks[1][2],
        MostAttacks(kGameMostAttacks[1][0], settings.attacks),
        MostAttacks(kGameMostAttacks[1][1], settings.attacks),
        MostAttacks(kGameMostAttacks[1][2], settings.attacks),
        g_attacksReady ? "" : " NOT written (not ready)");
    Log("attackers: at once: %d melee attacker(s) swing at once and %d close in (the game: 1 "
        "and 3)%s; each enemy waits 1/%.2f as long between attacks (difficulty 1: %.2f..%.2f s, "
        "was %.2f..%.2f)%s",
        settings.atOnce > kGameAtOnce ? settings.atOnce : kGameAtOnce,
        settings.atOnce > kGameAtOnce ? Engaged(kGameEngaged, settings.atOnce) : kGameEngaged,
        g_atOnceReady ? "" : " NOT written (not ready)", settings.often,
        Gap(kGameAttackGaps[1], settings.often), Gap(kGameAttackGaps[25], settings.often),
        kGameAttackGaps[1], kGameAttackGaps[25], g_gapsReady ? "" : " NOT written (not ready)");
    float budget[kBudgets];
    float archers[kArcherCounts];
    Budgets(kGameBudget, settings.melee, budget);
    ArcherCounts(kGameArchers, settings.archers, archers);
    Log("attackers: ON: melee budget +%.1f (%.1f..%.1f)%s, archers +%.1f (%.2f..%.2f, "
        "%.2f..%.2f)%s, one-archer rule %s, archers with melee %s",
        settings.melee, budget[0], budget[kBudgets - 1], g_tablesReady ? "" : " NOT written",
        settings.archers, archers[0], archers[3], archers[4], archers[7],
        g_tablesReady ? "" : " NOT written", g_jumpReady ? "off" : "kept",
        together ? (g_ranged.load() ? "ON (a mixed wave is an arrow wave; melee in ranged waves keeps its melee attacking)"
                                    : "ON (a mixed wave is an arrow wave: with melee in ranged waves off its melee only wait)")
                 : (settings.together ? "NOT ready" : "off"));
    Log("attackers: archers %s (more_attackers.txt %s): %s",
        together ? "join" : "apart",
        settings.archersWord == 1   ? "\"archers join\""
        : settings.archersWord == 0 ? "\"archers apart\""
                                    : "third number, no archers word",
        together ? "each script melee wave against Jin also has the archers the game chooses shoot, one after "
                   "another, while its melee attack"
                 : "archers shoot only in arrow waves and wait (role 2) through every melee wave, as from "
                   "2026-12-03");
    const char* rule = !free ? "keeps the game's rule"
                       : ruleWritten ? "lets melee groups form as a melee wave does"
                                     : "NOT changed (not ready)";
    const char* waves = !free ? "as the game's"
                        : g_arrowHook ? "get melee attackers"
                                      : "NOT changed (not ready)";
    Log("attackers: archers not counted %s: an arrow wave %s, the script's arrow waves %s",
        free ? "ON" : "off", rule, waves);
    Log("attackers: melee in ranged waves %s: while archers or a grenadier shoot, the melee "
        "attackers are told to attack as in a melee wave (up to %d at once), not held back",
        !g_rangedHook ? "NOT ready" : (settings.ranged ? "ON" : "off"),
        settings.atOnce > kGameAtOnce ? settings.atOnce : kGameAtOnce);
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "attackers"; }
    bool Install(const feature::InstallCtx& c) override {
        attackers::Install(c.base);
        return true;
    }
    void Remove() override {
        attackers::Remove();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // more_attackers.txt: "<melee> <archers> <together> <free archers> <crowd>
        // <attacks> <at once> <often> <archer gap> <melee in ranged waves>", each optional. More melee enemies and
        // archers attack at once, archers shoot while the melee enemies attack (off by
        // default: the melee then only wait), archers are not counted in the melee attack
        // slots, melee waves get up to <crowd> attackers and last <attacks> times as many
        // attacks, <at once> of them swing at the same time, each enemy waits 1/<often> as
        // long between attacks, and an arrow wave's archers draw one after another,
        // <archer gap> seconds apart, and the melee attackers keep attacking while a ranged wave
        // runs (<melee in ranged waves>, on unless 0) (MoreAttackers.h).
        {
            switches::Stream file(v.Dir(), L"more_attackers.txt");
            const bool on = static_cast<bool>(file);
            std::string text;
            if (on) {
                text.assign(std::istreambuf_iterator<char>(file), {});
            }
            attackers::Set(on, attackers::Parse(text.c_str()));
            // The rescue's words (`rescue on|off`, `rescue_count`, `rescue_range`, `rescue_alarm`;
            // Rescue.h, docs/RESCUE-AGGRESSION.md).
            rescue::SetSettings(on, rescue::Parse(text.c_str()));
            // The brutes' press (`press on|off`, `press_range`, `press_turn`; BrutePress.h).
            brutepress::SetSettings(on, brutepress::Parse(text));
        }
    }
    // The rescue: Jin's kills and their rescuers, on the game's thread.
    void OnImage(const feature::ImageCtx& ctx) override { rescue::OnImage(ctx); }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::attackers
