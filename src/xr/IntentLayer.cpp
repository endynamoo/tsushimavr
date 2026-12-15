#include "xr/IntentLayer.h"

#include <windows.h>

#include <atomic>
#include <mutex>
#include <string>

#include "common/Log.h"

namespace tsv::xr::intentlayer {
namespace {

std::mutex g_lock;
intents::Tracker g_tracker;
std::atomic<uint8_t> g_settings{63};  // bits: intents, edges, put-away, xy_keep, crouch_fast, focus_on_input (all on)

void Say(const std::string& line) {
    if (!line.empty()) Log("%s", line.c_str());
}

}  // namespace

void Begin(intents::Intent intent, const char* source) {
    std::string closed;
    {
        std::lock_guard lock(g_lock);
        g_tracker.Begin(intent, source ? source : "?", GetTickCount64(), &closed);
    }
    Say(closed);
}

void BeginIfNone(intents::Intent intent, const char* source) {
    std::lock_guard lock(g_lock);
    if (!g_tracker.IsOpen(intent)) g_tracker.Begin(intent, source ? source : "?", GetTickCount64(), nullptr);
}

bool IsOpen(intents::Intent intent) {
    std::lock_guard lock(g_lock);
    return g_tracker.IsOpen(intent);
}

void Step(intents::Intent intent, const char* step) {
    std::lock_guard lock(g_lock);
    g_tracker.Step(intent, step ? step : "?");
}

void End(intents::Intent intent, intents::Result result, const char* detail) {
    std::string line;
    {
        std::lock_guard lock(g_lock);
        g_tracker.End(intent, result, detail ? detail : "", GetTickCount64(), &line);
    }
    Say(line);
}

void Tick(uint64_t nowMs, const char* raw) {
    std::string expired, summary;
    bool summed = false;
    {
        std::lock_guard lock(g_lock);
        g_tracker.Expire(nowMs, &expired);
        if (raw) summed = g_tracker.Summary(nowMs, &summary, true);
    }
    Say(expired);
    if (summed) {
        const intents::Settings s = Current();
        Log("intents: in 10 s: %s; raw OpenXR presses: %s (vr_input.txt intents %s, input_edges %s, "
            "crouch_putaway %s, xy_keep %s, crouch_fast %s, focus_on_input %s)",
            summary.c_str(), raw ? raw : "not read", s.intents ? "on" : "off", s.edges ? "on" : "off",
            s.putAway ? "on" : "off", s.xyKeep ? "on" : "off", s.crouchFast ? "on" : "off",
            s.focusOnInput ? "on" : "off");
    }
}

void SetSettings(const intents::Settings& s) {
    g_settings.store(static_cast<uint8_t>((s.intents ? 1 : 0) | (s.edges ? 2 : 0) | (s.putAway ? 4 : 0) |
                                          (s.xyKeep ? 8 : 0) | (s.crouchFast ? 16 : 0) |
                                          (s.focusOnInput ? 32 : 0)),
                     std::memory_order_relaxed);
}

intents::Settings Current() {
    const uint8_t bits = g_settings.load(std::memory_order_relaxed);
    intents::Settings s;
    s.intents = (bits & 1) != 0;
    s.edges = (bits & 2) != 0;
    s.putAway = (bits & 4) != 0;
    s.xyKeep = (bits & 8) != 0;
    s.crouchFast = (bits & 16) != 0;
    s.focusOnInput = (bits & 32) != 0;
    return s;
}

}  // namespace tsv::xr::intentlayer
