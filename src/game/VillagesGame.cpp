#include "game/VillagesGame.h"

#include <windows.h>

#include <mutex>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"

namespace tsv::villages {
namespace {

// The most problems written to the log for one read: a broken file must not flood it.
constexpr size_t kMostProblemLines = 40;
// ReadSwitch comes every 500 ms; the file's time is looked at every fourth (2 s).
constexpr int kEveryCalls = 4;

std::mutex g_lock;  // g_table
std::shared_ptr<const Table> g_table = std::make_shared<const Table>();

// Control thread only.
int g_calls = 0;
bool g_read = false;
bool g_there = false;
FILETIME g_stamp{};
uint64_t g_size = 0;

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    if (g_read && ++g_calls % kEveryCalls != 0) return;
    static const wchar_t* kFile = L"villages.txt";
    const std::wstring path = dir + kFile;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const bool there = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) != 0;
    const FILETIME stamp = there ? data.ftLastWriteTime : FILETIME{};
    const uint64_t size = there ? (static_cast<uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow : 0;
    if (g_read && there == g_there && size == g_size && CompareFileTime(&stamp, &g_stamp) == 0) return;
    const bool first = !g_read;
    g_read = true;
    g_there = there;
    g_stamp = stamp;
    g_size = size;
    bool on = false;
    const std::string text = there ? switches::SwitchText(dir, kFile, &on) : std::string();
    auto table = std::make_shared<const Table>(Parse(on ? text : std::string()));
    if (!on) {
        Log("villages: %s: every village keeps the built-in defaults (the economy's trade pick, no roles, "
            "the %dh cap, on)",
            there ? "villages.txt is off for this run" : "no villages.txt", economy::Tuning{}.capHours);
    } else {
        Log("villages: villages.txt %s (%d lines): %s", first ? "read" : "read again (it changed)", table->lines,
            SummaryLine(*table).c_str());
        size_t n = 0;
        for (const Problem& p : table->problems) {
            if (n++ >= kMostProblemLines) {
                Log("villages: ... and %d more problems in villages.txt",
                    static_cast<int>(table->problems.size() - kMostProblemLines));
                break;
            }
            Log("villages: villages.txt %s", ProblemLine(p).c_str());
        }
    }
    std::lock_guard lock(g_lock);
    g_table = std::move(table);
}

std::shared_ptr<const Table> Current() {
    std::lock_guard lock(g_lock);
    return g_table;
}

// The feature table's row (docs/FEATURE-BASE.md): the file's read from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "villages"; }
    std::wstring_view Switch() const override { return L"villages.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override { villages::ReadSwitch(v.Dir()); }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::villages
