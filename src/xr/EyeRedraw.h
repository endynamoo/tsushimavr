#pragma once

// Whether the headset's eyes have to be drawn again this frame (HeadTracking.cpp
// RenderTestPattern; docs/FRAME-TIME.md "The headset's own drawing").
//
// Why: the game makes about 32 pairs a second and the headset asks for 90 or 120. Until
// 2026-12-28 the mod drew both eyes, their overlays and the HUD's image again for every one of
// them, from the same two game images: in bout410 ("xr starve: 117 loops ... new 32, no new image
// 0, waiting for the other eye 58, copy not done 26") 85 of 117 drawings a second made the
// picture that was already there, on the same GPU the game was waiting for ("held back by the
// GPU" in 1211 of 1281 windows over 37 bouts). OpenXR lets a layer name a swapchain whose image
// was released earlier: "only one image index is implicitly referenced per frame, the one
// corresponding to the last call to xrReleaseSwapchainImage" (xrEndFrame, OpenXR 1.0). The mod's
// black cover and its menu panel have always been sent so. So when nothing that goes into the
// picture has changed, the frame is sent with the images drawn before. The headset's rate does not change: every frame is still sent, at
// the same time, with the same picture and the same pose.
//
// What makes a drawing new: another game image in an eye, and what moves by itself over it (the
// vignette and its cues, the game UI's fade in the eyes). While something is up that follows the
// hands or a clock of its own (the VR menu, the calibration prompt, the skip ring, a made frame of
// the frame generation, a recording, the debug lines) every frame is drawn as before. And nothing
// is kept longer than kKeepMostMs, so a change this list does not know of is late by one game
// image, not lost.
//
// No OpenXR or D3D12 here: tests/eye_redraw_selftest.cpp.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace tsv::eyeredraw {

inline constexpr const wchar_t* kSwitchFile = L"eye_redraw.txt";

// The longest an image is kept without a reason to draw it again.
inline constexpr uint64_t kKeepMostMs = 100;

// eye_redraw.txt: `always` (or `off`) draws every headset frame, as before 2026-12-28. No file, or
// any other text: only when something changed.
inline bool KeepsFromText(const std::string& text) {
    std::string word;
    for (size_t i = 0; i <= text.size(); ++i) {
        const char c = i < text.size() ? text[i] : '\n';
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (letter) {
            word += c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
            continue;
        }
        if (word == "always" || word == "off") return false;
        word.clear();
        if (c == '#') {  // a comment to the end of its line
            while (i < text.size() && text[i] != '\n') ++i;
        }
    }
    return true;
}

// FNV-1a over plain floats (never over a struct with padding).
inline uint64_t HashFloats(const float* values, size_t count, uint64_t hash = 1469598103934665603ull) {
    const auto* bytes = reinterpret_cast<const unsigned char*>(values);
    for (size_t i = 0; i < count * sizeof(float); ++i) {
        hash ^= bytes[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

// What this headset frame would show.
struct Picture {
    bool still = false;       // only game images from the head and what is hashed below
    uint64_t chain = 0;       // the eyes' swapchain (made again with a session)
    uint64_t image[2] = {};   // the game images' sequence numbers, left and right (0: none)
    uint64_t moving = 0;      // HashFloats of what changes by itself: the vignette, the UI's share
};

enum class Why : int {
    Image,   // another game image
    First,   // nothing drawn yet, the last drawing failed, or another swapchain
    Busy,    // something is up that moves by itself (not `still`)
    Moving,  // the vignette or the UI's share changed
    Old,     // kept for kKeepMostMs
    Always,  // eye_redraw.txt always, or the runtime refused a frame sent as it was
    Keep,    // nothing changed: the images drawn before are sent again
    Count
};
inline constexpr int kWhys = static_cast<int>(Why::Count);

class Keeper {
public:
    void SetOn(bool on) { on_ = on; }
    bool On() const { return on_; }

    // Asked once a headset frame, before anything is taken from the swapchains.
    Why Ask(const Picture& now, uint64_t ms) {
        Why why = Why::Keep;
        if (!on_ || refused_) {
            why = Why::Always;
        } else if (!drawn_ || now.chain != last_.chain) {
            why = Why::First;
        } else if (now.image[0] != last_.image[0] || now.image[1] != last_.image[1]) {
            why = Why::Image;
        } else if (!now.still || !last_.still) {
            // The frame after the last busy one is drawn too: it takes away what was up.
            why = Why::Busy;
        } else if (now.moving != last_.moving) {
            why = Why::Moving;
        } else if (ms - drawnMs_ >= kKeepMostMs) {
            why = Why::Old;
        }
        ++counts_[static_cast<int>(why)];
        kept_ = why == Why::Keep;
        return why;
    }
    // The frame was drawn and both images were released.
    void Drawn(const Picture& picture, uint64_t ms) {
        last_ = picture;
        drawnMs_ = ms;
        drawn_ = true;
    }
    // A drawing failed, or the swapchains were made again.
    void Forget() { drawn_ = false; }
    // The runtime's answer to the frame (xrEndFrame). A frame it refuses that was sent with the images
    // drawn before: this runtime does not take them, and every frame is drawn from here on. True then
    // (once), for the log.
    bool Ended(bool accepted) {
        const bool now = !accepted && kept_ && !refused_;
        kept_ = false;
        if (!accepted) drawn_ = false;
        refused_ = refused_ || now;
        return now;
    }

    // The counts since the last call.
    void Take(uint64_t out[kWhys]) {
        for (int i = 0; i < kWhys; ++i) {
            out[i] = counts_[i];
            counts_[i] = 0;
        }
    }

private:
    bool on_ = true;
    bool refused_ = false;
    bool kept_ = false;  // the frame being sent
    bool drawn_ = false;
    Picture last_;
    uint64_t drawnMs_ = 0;
    uint64_t counts_[kWhys] = {};
};

// The counts of a window of `seconds`, for the log.
inline void Describe(const uint64_t counts[kWhys], double seconds, char* out, size_t size) {
    uint64_t all = 0;
    for (int i = 0; i < kWhys; ++i) all += counts[i];
    const uint64_t kept = counts[static_cast<int>(Why::Keep)];
    const double s = seconds > 0.0 ? seconds : 1.0;
    std::snprintf(out, size,
                  "%.1f headset frames/s, the eyes drawn in %.1f (a new game image %.1f, the vignette or the UI's "
                  "fade %.1f, something up that moves %.1f, kept %llu ms %.1f, other %.1f), sent again as they were "
                  "%.1f",
                  static_cast<double>(all) / s, static_cast<double>(all - kept) / s,
                  static_cast<double>(counts[static_cast<int>(Why::Image)]) / s,
                  static_cast<double>(counts[static_cast<int>(Why::Moving)]) / s,
                  static_cast<double>(counts[static_cast<int>(Why::Busy)]) / s,
                  static_cast<unsigned long long>(kKeepMostMs),
                  static_cast<double>(counts[static_cast<int>(Why::Old)]) / s,
                  static_cast<double>(counts[static_cast<int>(Why::First)] + counts[static_cast<int>(Why::Always)]) / s,
                  static_cast<double>(kept) / s);
}

}  // namespace tsv::eyeredraw
