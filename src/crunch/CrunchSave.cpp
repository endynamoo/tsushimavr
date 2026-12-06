#include "crunch/CrunchSave.h"

#include <mutex>

namespace tsv::crunch::save {
namespace {

struct Hooked {
    int id;
    bool saved;  // else loaded
    Listener listener;
};

std::mutex g_mutex;    // the state
std::mutex g_ioMutex;  // the files: one save or load at a time
std::wstring g_dir;
bool g_ready = false;
bool g_dirty = false;
State g_state;
std::vector<Hooked> g_listeners;
int g_nextId = 1;

std::string SlotOrFallback(std::string_view slot) {
    return SlotIdValid(slot) ? std::string(slot) : std::string(kFallbackSlot);
}

void Notify(bool saved, std::string_view slot) {
    std::vector<Listener> call;
    {
        std::lock_guard lock(g_mutex);
        for (const Hooked& h : g_listeners) {
            if (h.saved == saved) {
                call.push_back(h.listener);
            }
        }
    }
    for (const Listener& l : call) {
        l(slot);
    }
}

}  // namespace

void Init(const std::wstring& dir) {
    std::lock_guard lock(g_mutex);
    g_dir = dir;
    g_state = State{};
    g_state.slot = kFallbackSlot;
    g_dirty = false;
    g_ready = true;
}

bool Ready() {
    std::lock_guard lock(g_mutex);
    return g_ready;
}

Zone Get(std::string_view zone) {
    std::lock_guard lock(g_mutex);
    const auto it = g_state.zones.find(std::string(zone));
    return it == g_state.zones.end() ? Zone{} : it->second;
}

bool Has(std::string_view zone) {
    std::lock_guard lock(g_mutex);
    return g_state.zones.count(std::string(zone)) != 0;
}

void Set(std::string_view zone, ZoneState state) {
    std::lock_guard lock(g_mutex);
    Zone& z = g_state.zones[std::string(zone)];
    if (z.state != state || z.changedAt == 0.0) {
        z.state = state;
        z.changedAt = g_state.playClock;
        g_dirty = true;
    }
}

void Set(std::string_view zone, const Zone& value) {
    std::lock_guard lock(g_mutex);
    g_state.zones[std::string(zone)] = value;
    g_dirty = true;
}

void SetRaidIn(std::string_view zone, double seconds) {
    std::lock_guard lock(g_mutex);
    Zone& z = g_state.zones[std::string(zone)];
    z.raidAt = seconds < 0.0 ? kNoRaid : g_state.playClock + seconds;
    g_dirty = true;
}

std::vector<std::pair<std::string, Zone>> Zones() {
    std::lock_guard lock(g_mutex);
    return {g_state.zones.begin(), g_state.zones.end()};
}

bool Flag(std::string_view name) {
    std::lock_guard lock(g_mutex);
    const auto it = g_state.flags.find(std::string(name));
    return it != g_state.flags.end() && (it->second == "true" || it->second == "1");
}

void SetFlag(std::string_view name, bool on) { SetValue(name, on ? "true" : "false"); }

std::string Value(std::string_view name, std::string_view fallback) {
    std::lock_guard lock(g_mutex);
    const auto it = g_state.flags.find(std::string(name));
    return it == g_state.flags.end() ? std::string(fallback) : it->second;
}

void SetValue(std::string_view name, std::string_view value) {
    std::lock_guard lock(g_mutex);
    std::string& v = g_state.flags[std::string(name)];
    if (v != value) {
        v = std::string(value);
        g_dirty = true;
    }
}

void ClearFlag(std::string_view name) {
    std::lock_guard lock(g_mutex);
    g_dirty |= g_state.flags.erase(std::string(name)) != 0;
}

double PlayClock() {
    std::lock_guard lock(g_mutex);
    return g_state.playClock;
}

void AdvancePlayClock(double seconds) {
    if (!(seconds > 0.0)) {
        return;
    }
    std::lock_guard lock(g_mutex);
    g_state.playClock += seconds;  // not "dirty": the clock alone is not worth a write
}

bool OnGameSaved(std::string_view slotName) {
    const std::string slot = SlotOrFallback(slotName);
    bool ok = false;
    {
        std::lock_guard io(g_ioMutex);
        State snapshot;
        std::wstring dir;
        {
            std::lock_guard lock(g_mutex);
            if (!g_ready) {
                return false;
            }
            snapshot = g_state;
            dir = g_dir;
        }
        std::string error;
        ok = SaveSlot(dir, slot, snapshot, &error);
        std::lock_guard lock(g_mutex);
        if (ok) {
            g_state.slot = slot;
            // A change made while the file was written is still unsaved.
            g_dirty = !(g_state.zones == snapshot.zones && g_state.flags == snapshot.flags);
        }
    }
    if (ok) {
        Notify(true, slot);
    }
    return ok;
}

LoadResult OnGameLoaded(std::string_view slotName) {
    const std::string slot = SlotOrFallback(slotName);
    LoadResult result;
    {
        std::lock_guard io(g_ioMutex);
        std::wstring dir;
        {
            std::lock_guard lock(g_mutex);
            if (!g_ready) {
                result.note = "not initialised";
                return result;
            }
            dir = g_dir;
        }
        State loaded;
        result = LoadSlot(dir, slot, &loaded);
        std::lock_guard lock(g_mutex);
        g_state = std::move(loaded);
        g_state.slot = slot;
        g_dirty = false;
    }
    Notify(false, slot);
    return result;
}

std::string CurrentSlot() {
    std::lock_guard lock(g_mutex);
    return g_state.slot;
}

bool Dirty() {
    std::lock_guard lock(g_mutex);
    return g_dirty;
}

int OnSavedListener(Listener listener) {
    std::lock_guard lock(g_mutex);
    g_listeners.push_back({g_nextId, true, std::move(listener)});
    return g_nextId++;
}

int OnLoadedListener(Listener listener) {
    std::lock_guard lock(g_mutex);
    g_listeners.push_back({g_nextId, false, std::move(listener)});
    return g_nextId++;
}

void RemoveListener(int id) {
    std::lock_guard lock(g_mutex);
    std::erase_if(g_listeners, [id](const Hooked& h) { return h.id == id; });
}

State Snapshot() {
    std::lock_guard lock(g_mutex);
    return g_state;
}

void ResetForTests() {
    std::lock_guard lock(g_mutex);
    g_dir.clear();
    g_ready = false;
    g_dirty = false;
    g_state = State{};
    g_listeners.clear();
}

}  // namespace tsv::crunch::save
