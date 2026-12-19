#pragma once

// Native stereo, workstream C (docs/NATIVE-STEREO.md B12-C): the temporal history kept per eye,
// the presents keyed by the engine's frame id, the pace of one tick per pair, the headset's eye
// size and the hang guard. Each is its own word in native_stereo.txt, all off by default, read
// with the rest of the file (twice a second; eye_size= at start only). No game or Windows code
// here: tests/stereo_history_selftest.cpp. StereoHistoryGame.cpp hooks the game with it, and
// only when native_stereo.txt says `on` at start (without the file nothing here runs, so the
// alternating eyes (AER) stay exactly as they are).
//
// Places, GhostOfTsushima.exe v1053.9.1110.1020, our own static disassembly [static]:
// - AA resolve +0x615010 (rcx the AA object +0x338AF90). Its TAA path binds the render-target
//   set +0x8788 (the resolved image), resolves into it (+0x7E8180, with the main camera
//   +0x1EF09D0), then binds the set +0x640 and draws the resolved image into it with the
//   game's full-screen copy +0x7EAC40 (the call at +0x615212, source +0x8788's first texture,
//   [set+0x88]). +0x640 is the AA's output copy (kept for the next frame's passes); the
//   resolve's own history is +0x19320 (see kHistorySets, history_eyes=1). The
//   sets are 0x628 bytes (destructor +0x4DC3C0 over +0x18..+0xB2A0), each texture 0xA8 bytes
//   from +0x88, the count at +0x618; all of them are in one list at AA +0x1D498 (+0x4EB310) and
//   made again by +0x608230 when the AA changes (+0x614160 sets +0x12F21).
// - The Present wrapper +0x434AC0 (vtable +0x110BB68 slot 10): just before
//   IDXGISwapChain::Present (`call [rax+0x40]` at +0x435237) it gives the latency markers 4 and
//   5 (+0x409300's object, slot +0x28) the frame id [params+0] (`mov ebx, [r14]` at
//   +0x435213). The tick gives the same markers 0, 1 and 6 the frame counter +0x1A06750 (at
//   +0x4C4850, +0x4C48BD, +0x4C4DB6; the tick adds 1 to it at +0x4C47ED). One marker object,
//   one frame id per frame: so the present's id is the tick's counter. That last step is our
//   reading of the marker calls [not verified live]; the 10 s line measures it.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace tsv::stereohistory {

// --- The words ---------------------------------------------------------------------------------

struct Words {
    // history_keep=left: the second render (the right eye) does not draw its image into the
    // TAA history (+0x640): the history keeps the left eye's own last image, and the left eye's
    // temporal update gets the left eye's own last camera (as eye_history=1, for the left eye
    // only). history_keep=off (the default): as before, each render overwrites it.
    bool keepLeft = false;
    // present_key=frame: each present's camera record found by the engine's frame id and its
    // place in the tick (the tick's first present the left eye, its second the right eye).
    // present_key=count (the default): one present after the other, as before.
    bool keyFrame = false;
    // pace=pair: the fps cap waits once per pair (before the left eye's present), at the
    // headset's rate; the right eye's present follows it at once. pace=present (the default):
    // every present waits on the grid, as before.
    bool pacePair = false;
    // eye_size=1: with no resolution.txt, the game renders at the headset's own eye size
    // (resolution.txt `eye`). Read at start only (the swapchain is made once).
    bool eyeSize = false;
    // hang_guard=1: the crash guard (native_stereo_try.txt) stays for the whole run, not only the
    // first 1200 second renders, so a hang or crash at any time is seen at the next start (B8:
    // a normal close does not count); and a second render that runs over kHangMs is logged.
    bool hangGuard = false;
    // history_eyes=1: each eye its own temporal targets. The right eye gets a second copy of
    // each, made once the game's own way (kHistorySets below), and swapped into the AA object
    // for the whole second render: the TAA's output copy (+0x640), the resolve's history
    // (+0x19320) and the screen effect's two (+0x19948, +0x19F70). Each eye's temporal update
    // then gets its own last camera. Supersedes history_keep=left while it works.
    bool historyEyes = false;
};

inline bool Same(const Words& a, const Words& b) {
    return a.keepLeft == b.keepLeft && a.keyFrame == b.keyFrame && a.pacePair == b.pacePair &&
           a.eyeSize == b.eyeSize && a.hangGuard == b.hangGuard &&
           a.historyEyes == b.historyEyes;
}

inline bool Yes(const std::string& v) {
    return v == "1" || v == "on" || v == "yes" || v == "true";
}
inline bool No(const std::string& v) {
    return v == "0" || v == "off" || v == "no" || v == "false";
}

// The same lines as syncstereo::ParseSwitch (`key=value` or `key value`, '#' a comment, any
// case); other keys are left to it. A value not understood leaves the word as it was.
inline Words ParseWords(const std::string& text) {
    Words w;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        for (char& c : line) {
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos) {
            line = line.substr(first);
            line.resize(line.find_last_not_of(" \t") + 1);
            std::string key = line, value;
            const size_t split = line.find_first_of("= \t");
            if (split != std::string::npos) {
                key = line.substr(0, split);
                const size_t from = line.find_first_not_of("= \t", split);
                value = from == std::string::npos ? std::string() : line.substr(from);
            }
            if (key == "history_keep") {
                if (value == "left" || Yes(value)) w.keepLeft = true;
                else if (value == "none" || value == "each" || No(value)) w.keepLeft = false;
            } else if (key == "present_key") {
                if (value == "frame" || value == "id" || Yes(value)) w.keyFrame = true;
                else if (value == "count" || No(value)) w.keyFrame = false;
            } else if (key == "pace") {
                if (value == "pair" || Yes(value)) w.pacePair = true;
                else if (value == "present" || No(value)) w.pacePair = false;
            } else if (key == "eye_size") {
                if (value == "eye" || Yes(value)) w.eyeSize = true;
                else if (value == "game" || No(value)) w.eyeSize = false;
            } else if (key == "history_eyes") {
                if (Yes(value)) w.historyEyes = true;
                else if (No(value)) w.historyEyes = false;
            } else if (key == "hang_guard") {
                if (Yes(value)) w.hangGuard = true;
                else if (No(value)) w.hangGuard = false;
            }
        }
        if (end == text.size()) break;
    }
    return w;
}

// --- Byte-checked places -----------------------------------------------------------------------

struct Site {
    uint32_t check;          // the bytes checked start here
    uint8_t bytes[144];
    size_t count;
    uint32_t hook;           // the hook's place (inside the checked bytes)
    uint32_t after;          // where a skip moves rip (0: the hook only reads)
    const char* what;
};

// AA resolve's copy of the resolved image into the TAA history (+0x6151F3..+0x615221):
//   mov rcx, [+0x1ECEC30]; lea r8, [r15+0x88]; lea r9d, [rbp+1]; movss [rsp+0x28], xmm6;
//   mov rdx, rdi; mov [rsp+0x20], ebp; call +0x7EAC40 (+0x615212); mov rdx, rdi;
//   mov rcx, r14; call +0x4E0320 (+0x61521D: +0x7E4170 over each of the history's textures, a
//   state change by our reading). The skip moves rip from the call to the instruction after it
// (+0x615217): the history set is still bound and that call still made; nothing is drawn.
inline constexpr Site kTaaCopy{
    0x6151F3,
    {0x48, 0x8B, 0x0D, 0xE6, 0x97, 0x8B, 0x01, 0x4D, 0x8D, 0x87, 0x88, 0x00, 0x00, 0x00, 0x44,
     0x8D, 0x4D, 0x01, 0xF3, 0x0F, 0x11, 0x74, 0x24, 0x28, 0x48, 0x8B, 0xD7, 0x89, 0x6C, 0x24,
     0x20, 0xE8, 0x29, 0x5A, 0x1D, 0x00, 0x48, 0x8B, 0xD7, 0x49, 0x8B, 0xCE, 0xE8, 0xFE, 0xB0,
     0xEC, 0xFF},
    47,
    0x615212,
    0x615217,
    "TAA history copy"};

// The call's target (rel32 at +0x615213, from +0x615217) must be the full-screen copy.
inline constexpr uint32_t kFullScreenCopy = 0x7EAC40;

// The Present wrapper's frame id (+0x435213..+0x43523C): mov ebx, [r14]; mov edx, 4;
// mov r8d, ebx; mov rcx, rax; mov r9, [rax]; call [r9+0x28]; mov rcx, [rsi+0x30];
// mov edx, r15d; mov r8d, [rsp+0x24]; mov rax, [rcx]; call [rax+0x40] (Present).
// The hook at +0x435216 reads ebx (the id), only reads.
inline constexpr Site kPresentId{
    0x435213,
    {0x41, 0x8B, 0x1E, 0xBA, 0x04, 0x00, 0x00, 0x00, 0x44, 0x8B, 0xC3, 0x48, 0x8B, 0xC8,
     0x4C, 0x8B, 0x08, 0x41, 0xFF, 0x51, 0x28, 0x48, 0x8B, 0x4E, 0x30, 0x41, 0x8B, 0xD7,
     0x44, 0x8B, 0x44, 0x24, 0x24, 0x48, 0x8B, 0x01, 0xFF, 0x50, 0x40},
    39,
    0x435216,
    0,
    "Present wrapper's frame id"};

// The tick's `inc dword [rip+X]` (+0x4C47ED, 6 bytes): X must lead to kFrameCounter.
inline constexpr uint32_t kTickInc = 0x4C47ED;
inline constexpr uint32_t kFrameCounter = 0x1A06750;

inline bool SiteMatches(const uint8_t* image, size_t size, const Site& s) {
    return image && s.check + s.count <= size && std::memcmp(image + s.check, s.bytes, s.count) == 0;
}

// A rel32 call or jump's target, from the instruction's place and its length.
inline uint32_t Rel32Target(const uint8_t* image, size_t size, uint32_t at, uint32_t length) {
    if (!image || at + length > size || length < 5) return 0;
    int32_t rel = 0;
    std::memcpy(&rel, image + at + length - 4, sizeof(rel));
    return static_cast<uint32_t>(static_cast<int64_t>(at) + length + rel);
}

// Every place this module needs, checked in the game's image (or the exe file's .text mapped at
// its RVAs). Which ones were found.
struct Found {
    bool taaCopy = false;
    bool presentId = false;
    bool counter = false;
};

inline Found CheckPlaces(const uint8_t* image, size_t size) {
    Found f;
    f.taaCopy = SiteMatches(image, size, kTaaCopy) &&
                Rel32Target(image, size, 0x615212, 5) == kFullScreenCopy;
    f.presentId = SiteMatches(image, size, kPresentId);
    f.counter = image && kTickInc + 6 <= size && image[kTickInc] == 0xFF &&
                image[kTickInc + 1] == 0x05 &&
                Rel32Target(image, size, kTickInc, 6) == kFrameCounter;
    return f;
}

// --- Two of each temporal target (history_eyes=1) [static] ---------------------------------------
//
// The AA object (+0x338AF90) holds its render-target sets by value (0x628 bytes each; made
// empty by +0x4DBB90, textures of 0xA8 from +0x88, their count at +0x618). All of them get their
// textures once, in the AA's init +0x617AC0 (its only caller +0x4C460F) and the screen effect's
// init +0xAF9BA0 (its only caller +0x6184B4, inside the AA's init); +0x608230 (the AA changed)
// remakes only the sets from +0x11618. No resolution change remakes them: a set's size class
// (+0x8) is followed every frame by +0x4E03A0 (over the list at AA +0x1D498 in +0x617130, and
// for +0x19320 in AA resolve itself at +0x61523D). The right eye's copies are made the same way:
//   +0x640    the TAA's output copy: +0x4DDA30(the template pool +0x1CD60B0, 5, 0, set), as at
//             +0x617BF5 (the pool's set 5 gives its size and formats); listed (+0x4EB310)
//   +0x19320  the TAA resolve's history (read by the resolve, [rsp+0x20] at +0x6151C4; written
//             at the end of AA resolve, +0x615236..+0x615282): +0x4DE6B0(set, 1, 1, {0x81},
//             0x29, 0, 0, 1, 1), as at +0x6181D1 (0x81 from +0x617F68); not listed (as the game)
//   +0x19948  the screen effect's history (+0xAF8EF0 copies into it at +0xAF997D):
//             +0x4DE6B0(set, 1, 1, {[+0x1A20610] & ~0xC}, 0x29, 0, 0, 1, 1), as at +0xAF9C99
//   +0x19F70  the screen effect's second (+0xAF9A24): the same with {0x41}, as at +0xAF9CE1
// Each place is checked by its bytes and its call's target before anything is made.

inline constexpr uint32_t kAaObject = 0x338AF90;
inline constexpr uint32_t kSetSize = 0x628;
inline constexpr uint32_t kSetTextures = 0x618;   // the set's texture count (int)
inline constexpr uint32_t kSetList = 0x1D498;     // AA: the list of its sets
inline constexpr uint32_t kTemplatePool = 0x1CD60B0;
inline constexpr uint32_t kSeFormat = 0x1A20610;  // the screen effect's first format (& ~0xC)
inline constexpr uint32_t kSetCtor = 0x4DBB90;
inline constexpr uint32_t kSetFromTemplate = 0x4DDA30;
inline constexpr uint32_t kSetCreate = 0x4DE6B0;
inline constexpr uint32_t kListPush = 0x4EB310;

enum class Made : uint8_t { Template5, Format81, SeFirst, SeSecond };

struct HistorySet {
    uint32_t offset;  // in the AA object
    Made made;
    bool listed;      // pushed on AA +0x1D498, as the game does for this one
    int group;        // 0 the TAA's, 1 the screen effect's: a group is swapped whole or not at all
    const char* what;
};

inline constexpr HistorySet kHistorySets[4] = {
    {0x640, Made::Template5, true, 0, "TAA output copy +0x640"},
    {0x19320, Made::Format81, false, 0, "TAA history +0x19320"},
    {0x19948, Made::SeFirst, true, 1, "screen effect history +0x19948"},
    {0x19F70, Made::SeSecond, true, 1, "screen effect history +0x19F70"},
};

// lea r9, [rsi+0x640]; xor r8d, r8d; lea edx, [r12+5]; lea rcx, [rip -> +0x1CD60B0];
// call +0x4DDA30 (r12 is 0: xor r12d, r12d at +0x617B01).
inline constexpr Site kTaaMade{
    0x617BF5,
    {0x4C, 0x8D, 0x8E, 0x40, 0x06, 0x00, 0x00, 0x45, 0x33, 0xC0, 0x41, 0x8D, 0x54, 0x24, 0x05,
     0x48, 0x8D, 0x0D, 0xA5, 0xE4, 0x6B, 0x01, 0xE8, 0x20, 0x5E, 0xEC, 0xFF},
    27, 0, 0, "TAA output copy's making"};
// mov dword [rsp+0x70], 0x81 (the history's format).
inline constexpr Site kFormat81{0x617F68, {0xC7, 0x44, 0x24, 0x70, 0x81, 0x00, 0x00, 0x00}, 8, 0, 0,
                                "TAA history's format"};
// +0x6181D1..+0x61820B: the args above for +0x19320, call +0x4DE6B0 at +0x618207.
inline constexpr Site kHistoryMade{
    0x6181D1,
    {0xC7, 0x44, 0x24, 0x40, 0x01, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x8E, 0x20, 0x93, 0x01, 0x00,
     0xC7, 0x44, 0x24, 0x38, 0x01, 0x00, 0x00, 0x00, 0x4C, 0x8D, 0x4C, 0x24, 0x70, 0xBA, 0x01,
     0x00, 0x00, 0x00, 0x4C, 0x89, 0x64, 0x24, 0x30, 0x4C, 0x89, 0x64, 0x24, 0x28, 0x44, 0x8B,
     0xC2, 0xC7, 0x44, 0x24, 0x20, 0x29, 0x00, 0x00, 0x00, 0xE8, 0xA4, 0x64, 0xEC, 0xFF},
    59, 0, 0, "TAA history's making"};
// +0xAF9C99..+0xAF9D23: both screen effect sets (calls at +0xAF9CDC and +0xAF9D1F).
inline constexpr Site kScreenMade{
    0xAF9C99,
    {0x8B, 0x05, 0x71, 0x69, 0xF2, 0x00, 0x48, 0x8D, 0x8B, 0x48, 0x99, 0x01, 0x00, 0xC7, 0x44,
     0x24, 0x40, 0x01, 0x00, 0x00, 0x00, 0x4C, 0x8D, 0x4C, 0x24, 0x60, 0xC7, 0x44, 0x24, 0x38,
     0x01, 0x00, 0x00, 0x00, 0xBA, 0x01, 0x00, 0x00, 0x00, 0x83, 0xE0, 0xF3, 0x48, 0x89, 0x74,
     0x24, 0x30, 0x48, 0x89, 0x74, 0x24, 0x28, 0x44, 0x8B, 0xC2, 0x89, 0x44, 0x24, 0x60, 0xC7,
     0x44, 0x24, 0x20, 0x29, 0x00, 0x00, 0x00, 0xE8, 0xCF, 0x49, 0x9E, 0xFF, 0xC7, 0x44, 0x24,
     0x40, 0x01, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x8B, 0x70, 0x9F, 0x01, 0x00, 0xC7, 0x44, 0x24,
     0x38, 0x01, 0x00, 0x00, 0x00, 0x4C, 0x8D, 0x4C, 0x24, 0x68, 0xBA, 0x01, 0x00, 0x00, 0x00,
     0x48, 0x89, 0x74, 0x24, 0x30, 0x48, 0x89, 0x74, 0x24, 0x28, 0x44, 0x8B, 0xC2, 0xC7, 0x44,
     0x24, 0x20, 0x29, 0x00, 0x00, 0x00, 0xC7, 0x44, 0x24, 0x68, 0x41, 0x00, 0x00, 0x00, 0xE8,
     0x8C, 0x49, 0x9E, 0xFF},
    139, 0, 0, "screen effect's making"};
// lea rax, [r14+0x640]; mov rcx, rsi (the list); lea rdx, [rbp+0x20]; mov [rbp+0x20], rax;
// call +0x4EB310 (the list's push, given a pointer to the set's address).
inline constexpr Site kListed{
    0x6137C3,
    {0x49, 0x8D, 0x86, 0x40, 0x06, 0x00, 0x00, 0x48, 0x8B, 0xCE, 0x48, 0x8D, 0x55, 0x20, 0x48,
     0x89, 0x45, 0x20, 0xE8, 0x36, 0x7B, 0xED, 0xFF},
    23, 0, 0, "the sets' list push"};
// lea rcx, [rbx+0x640]; call +0x4DBB90 (the AA's constructor making +0x640 empty).
inline constexpr Site kMadeEmpty{0x6068D3,
                                 {0x48, 0x8D, 0x8B, 0x40, 0x06, 0x00, 0x00, 0xE8, 0xB1, 0x52, 0xED, 0xFF},
                                 12, 0, 0, "the set's constructor"};

inline bool HistoryPlacesFound(const uint8_t* image, size_t size) {
    return SiteMatches(image, size, kTaaMade) &&
           Rel32Target(image, size, 0x617C0B, 5) == kSetFromTemplate &&
           Rel32Target(image, size, 0x617C04, 7) == kTemplatePool &&
           SiteMatches(image, size, kFormat81) && SiteMatches(image, size, kHistoryMade) &&
           Rel32Target(image, size, 0x618207, 5) == kSetCreate &&
           SiteMatches(image, size, kScreenMade) &&
           Rel32Target(image, size, 0xAF9C99, 6) == kSeFormat &&
           Rel32Target(image, size, 0xAF9CDC, 5) == kSetCreate &&
           Rel32Target(image, size, 0xAF9D1F, 5) == kSetCreate && SiteMatches(image, size, kListed) &&
           Rel32Target(image, size, 0x6137D5, 5) == kListPush && SiteMatches(image, size, kMadeEmpty) &&
           Rel32Target(image, size, 0x6068DA, 5) == kSetCtor && size > 0x617B04 &&
           image[0x617B01] == 0x45 && image[0x617B02] == 0x33 && image[0x617B03] == 0xE4;
}

// A set's bytes may be moved to another place only if none of its qwords points into itself.
inline bool NoSelfPointers(const uint8_t* bytes, size_t size, uint64_t at) {
    for (size_t i = 0; i + 8 <= size; i += 8) {
        uint64_t v = 0;
        std::memcpy(&v, bytes + i, sizeof(v));
        if (v >= at && v < at + size) return false;
    }
    return true;
}

// A made copy is used only when it has as many textures as the game's set (and some).
inline bool SameShape(int32_t gameTextures, int32_t copyTextures) {
    return gameTextures > 0 && gameTextures == copyTextures;
}

// Which eyes' temporal updates get their own last camera: the left with history_keep=left, both
// with history_eyes working.
inline bool OwnPrevious(int phase, bool keepLeft, bool eyesWorking) {
    return eyesWorking || (keepLeft && phase == 0);
}

// history_keep=left's skip of the right eye's copy: not while each eye has its own targets.
inline bool SkipsRightCopy(bool keepLeft, bool eyesWorking) { return keepLeft && !eyesWorking; }

// --- Present keying ----------------------------------------------------------------------------

// The place of each present in its frame id: the first present with an id is 0 (the left eye),
// the next with the same id 1 (the right eye), and so on. A new id starts again at 0. Ids
// going back (a wrap or a load) start again too.
class PresentOrdinal {
public:
    int Next(uint32_t id) {
        if (have_ && id == last_) {
            ++ordinal_;
        } else {
            have_ = true;
            last_ = id;
            ordinal_ = 0;
        }
        return ordinal_;
    }
    void Reset() { have_ = false; }

private:
    bool have_ = false;
    uint32_t last_ = 0;
    int ordinal_ = 0;
};

// Each tick's camera records by (frame counter, eye): the camera hook puts the left eye's, the
// second render the right eye's; the present looks its own up by (its frame id, its place).
// kSlots ticks are kept (the game renders a few frames ahead at most).
template <typename View>
class KeyedViews {
public:
    static constexpr int kSlots = 8;
    void Put(uint32_t frame, int eye, const View& view) {
        if (eye < 0 || eye > 1) return;
        Slot& s = slots_[frame % kSlots];
        if (!s.used || s.frame != frame) {
            s = Slot{};
            s.used = true;
            s.frame = frame;
        }
        s.view[eye] = view;
        s.has[eye] = true;
    }
    bool Get(uint32_t frame, int eye, View* out) const {
        if (eye < 0 || eye > 1) return false;
        const Slot& s = slots_[frame % kSlots];
        if (!s.used || s.frame != frame || !s.has[eye]) return false;
        if (out) *out = s.view[eye];
        return true;
    }
    // The newest frame put (0 with none), for the log's "id - newest" measure.
    uint32_t Newest() const {
        uint32_t best = 0;
        bool any = false;
        for (const Slot& s : slots_) {
            if (s.used && (!any || static_cast<int32_t>(s.frame - best) > 0)) {
                best = s.frame;
                any = true;
            }
        }
        return best;
    }
    void Clear() {
        for (Slot& s : slots_) s = Slot{};
    }

private:
    struct Slot {
        bool used = false;
        uint32_t frame = 0;
        bool has[2] = {false, false};
        View view[2]{};
    };
    Slot slots_[kSlots]{};
};

// What the present does with its record: the keyed one when found (Keyed), else the old way
// (Count): no id on this thread (the present is not inside the wrapper: frame generation's
// thread), or no record for (id, place).
enum class Key : uint8_t { Off, Keyed, NoId, NoRecord, Extra };

// The eye for a present's place in its tick: 0 and 1; a third present with the same id
// (Extra) is not a pair's image and keeps the old way.
inline Key KeyFor(bool on, bool haveId, int ordinal, bool found) {
    if (!on) return Key::Off;
    if (!haveId) return Key::NoId;
    if (ordinal > 1) return Key::Extra;
    return found ? Key::Keyed : Key::NoRecord;
}

// --- The pace (one tick per pair) --------------------------------------------------------------

// With native pairs each tick presents twice (B7's health: presents = ticks + second renders).
// xr/FpsCap.h's grid then gives every present one slot at the headset's rate (alternating eyes
// off), so a pair took two slots: the pairs ran at half the headset's rate under the cap
// [static, our own code: HeadTracking.cpp PaceGamePresent, g_capAlternating]. pace=pair: only a
// pair's first present (place 0) waits on the grid; its second goes at once. The cap stays the
// headset's rate, fixed: nothing here lowers it or makes it follow the load.
// fix/heroine-body (bouts 393/394, 2026-12-18): with the game's frame generation the presents come
// from AMD's presenter thread and the cap waits on the game's own thread instead, at each render's
// frame-generation configure call (UpscaleGame.cpp PaceOnGameThread), where no present id is
// known: every render waited, so a pair took two slots again ("pace=pair: 0 right-eye presents
// not paced" in every bout; at the runtime's 45 Hz the pairs were held to exactly 22.5 a second,
// the second render 22.15 ms = one slot). `secondRender`: the wait is asked while the pair's
// second render runs (syncstereo::InSecondRender): it goes at once too.
inline bool PaceSkips(bool pacePair, bool pairsPerTick, bool haveId, int ordinal,
                      bool secondRender = false) {
    return pacePair && pairsPerTick && ((haveId && ordinal >= 1) || secondRender);
}

// --- The hang guard ----------------------------------------------------------------------------

inline constexpr uint64_t kHangMs = 3000;     // a second render this long is logged as a hang
inline constexpr uint64_t kHangLogEveryMs = 5000;

// Whether a second render that started at `since` (ms, 0 = none running) has run over `limit`.
inline bool Hung(uint64_t since, uint64_t now, uint64_t limit = kHangMs) {
    return since != 0 && now >= since && now - since >= limit;
}

// fix/ns-hang-jobs: the hang guard, for the whole run (not only the first stretch). A second
// render still running at kHangFallBackMs: the run falls back to alternating eyes (AER) from
// when it returns, told in the log and the debug panel. Still running at kHangBailOutMs: it is
// not coming back (a job it waits on is gone, as on 2026-12-14: two job threads faulted and
// step 46 waited for their contexts), so the failure is written for the next start and the game
// is closed with the player told (Fail's close). A bail-out falls back too.
inline constexpr uint64_t kHangFallBackMs = 10000;
inline constexpr uint64_t kHangBailOutMs = 60000;
enum class HangStep : uint8_t { None, FallBack, BailOut };
inline HangStep HangGuardStep(uint64_t ms, bool fellBack, bool bailedOut) {
    if (!bailedOut && ms >= kHangBailOutMs) return HangStep::BailOut;
    if (!fellBack && !bailedOut && ms >= kHangFallBackMs) return HangStep::FallBack;
    return HangStep::None;
}

// With hang_guard=1 the guard is not cleared after its first stretch of second renders.
inline bool ClearsGuard(bool hangGuard) { return !hangGuard; }

// --- eye_size= ---------------------------------------------------------------------------------

// The resolution.txt text to use: resolution.txt's own when it is there; else `eye` when
// native_stereo.txt is `on` with eye_size=1; else none (the game's own size).
inline std::string ResolutionText(bool resolutionThere, const std::string& resolutionText,
                                  bool nativeOn, const Words& w) {
    if (resolutionThere) return resolutionText;
    if (nativeOn && w.eyeSize) return "eye";
    return std::string();
}

}  // namespace tsv::stereohistory
