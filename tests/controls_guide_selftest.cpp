// Offline checks for the launcher's Controls page (src/launcher/ControlsTable.h): the table
// (no label twice, every row in one of the page's contexts and with a gesture, its setting one
// of the launcher's, the lines short enough for their column) and the controls_seen flag that
// opens the page once, before the first Play (its round trip through the State file).

#include <cstdio>
#include <cstring>
#include <cwchar>
#include <set>
#include <string>

#include "launcher/ControlsTable.h"
#include "launcher/LauncherCore.h"

using namespace tsv;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

bool Filled(const wchar_t* text) { return text && text[0] != L'\0'; }

int Words(const wchar_t* text) {
    int words = 0;
    bool in = false;
    for (const wchar_t* c = text; *c; ++c) {
        const bool letter = *c != L' ';
        if (letter && !in) ++words;
        in = letter;
    }
    return words;
}

void TestTable() {
    using namespace controls;
    Check("table: rows", kControlCount > 40);
    std::set<std::wstring> labels;
    int perContext[static_cast<int>(Context::Count)] = {};
    for (const Control& c : kControls) {
        Check("table: each label once", labels.insert(c.label).second);
        Check("table: a label", Filled(c.label));
        Check("table: a gesture", Filled(c.how));
        Check("table: what it replaces", Filled(c.replaces));
        const Context context = ContextOf(c.group);
        Check("table: a context", context != Context::Count && Filled(ContextName(context)));
        Check("table: a group", c.group != Group::Count && Filled(GroupName(c.group)));
        if (context != Context::Count) ++perContext[static_cast<int>(context)];
        // A word or three (LAUNCHER-DESIGN.md "Words"), and lines that fit their column.
        Check("table: label a word or three", Words(c.label) >= 1 && Words(c.label) <= 3);
        Check("table: label short", std::wcslen(c.label) <= 17);
        Check("table: gesture one short line", std::wcslen(c.how) <= 30 && !std::wcschr(c.how, L'\n'));
        Check("table: no parentheses", !std::wcschr(c.label, L'(') && !std::wcschr(c.how, L'('));
        // Something to do it with: a controller part, or the body's own motion.
        Check("table: a part or a motion", c.part != Part::None || c.motion != Motion::None);
        Check("table: a part needs a hand", c.part == Part::None || c.hand != Hand::None);
        // The setting behind it is one the launcher writes.
        if (c.file) {
            bool known = false;
            for (const launcher::Setting& s : launcher::Settings()) {
                known = known || std::wcscmp(s.file, c.file) == 0;
            }
            Check("table: its setting is the launcher's", known);
        }
    }
    for (int i = 0; i < static_cast<int>(Context::Count); ++i) {
        Check("table: every tab has rows", perContext[i] > 0);
    }
    // A group's rows are together, so its heading is shown once.
    std::set<int> done;
    Group last = Group::Count;
    for (const Control& c : kControls) {
        if (c.group != last) {
            Check("table: a group's rows together", done.insert(static_cast<int>(c.group)).second);
            last = c.group;
        }
    }
    // The owner's decisions (docs/CONTROLS.md): no grip guards, standoffs marked changing.
    for (const Control& c : kControls) {
        Check("decisions: no guard by grip", std::wcscmp(c.label, L"Guard") != 0);
        if (c.group == Group::Standoffs) Check("decisions: standoffs are changing", c.status == Status::Changing);
        if (std::wcscmp(c.label, L"Start standoff") == 0) {
            Check("decisions: the standoff starts with the thumb rest", c.part == Part::ThumbRest);
        }
    }
    // The five tabs.
    Check("contexts: names", std::wcscmp(ContextName(Context::OnFoot), L"On foot") == 0 &&
                                 std::wcscmp(ContextName(Context::Riding), L"Riding") == 0 &&
                                 ContextName(Context::Count)[0] == L'\0');
    Check("contexts: horse is riding", ContextOf(Group::Horse) == Context::Riding);
    Check("contexts: bow and gadgets together",
          ContextOf(Group::Bow) == Context::BowGadgets && ContextOf(Group::Gadgets) == Context::BowGadgets);
    Check("contexts: defence is the sword's", ContextOf(Group::Defence) == Context::Sword);
}

void TestSeen() {
    using namespace controls;
    // The round trip through the State file, as SaveState writes it and LoadState reads it.
    for (const bool seen : {false, true}) {
        const std::string line = SeenLine(seen);
        Check("seen: a line of its own", !line.empty() && line.back() == '\n');
        Check("seen: the key", line.rfind(std::string(kSeenKey) + "=", 0) == 0);
        Check("seen: the line round trip", SeenFromLine(line.c_str()) == seen);
        const std::string text = "# TsushimaVR launcher.\nvr_profile=x\nskip_launcher=0\n" + line + "original.a=1\n";
        Check("seen: the file round trip", SeenFromText(text) == seen);
        std::string crlf;
        for (const char c : text) {
            if (c == '\n') crlf += '\r';
            crlf += c;
        }
        Check("seen: CRLF", SeenFromText(crlf) == seen);
    }
    Check("seen: missing is not seen", !SeenFromText("vr_profile=x\nskip_launcher=1\n") && !SeenFromText(""));
    Check("seen: other values", !SeenFromLine("controls_seen=0") && !SeenFromLine("controls_seen=") &&
                                    !SeenFromLine("controls_seen=10") && !SeenFromLine("controls_seen"));
    Check("seen: other keys", !SeenFromLine("controls_seen_x=1") && !SeenFromLine("xcontrols_seen=1") &&
                                  !SeenFromLine("skip_launcher=1"));
    Check("seen: last line without a newline", SeenFromText("a=1\ncontrols_seen=1"));
    // When the page opens by itself.
    Check("start: first time", ShowOnStart(false, false, false));
    Check("start: once only", !ShowOnStart(true, false, false));
    Check("start: not while Skip launcher counts down", !ShowOnStart(false, false, true));
    Check("start: asked for", ShowOnStart(true, true, false) && ShowOnStart(true, true, true));
    // The page is a section of Settings that players see.
    Check("page: Controls is 7", static_cast<int>(launcher::Page::Controls) == 7);
    Check("page: players see it", launcher::PageShown(launcher::Page::Controls, false) &&
                                      launcher::OpenPage(7, false) == launcher::Page::Controls);
    Check("page: first in Settings", launcher::SettingsPages(false).front() == launcher::Page::Controls);
}

}  // namespace

int main() {
    TestTable();
    TestSeen();
    std::printf("controls_guide_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
