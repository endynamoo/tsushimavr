// The cases shared with the village editor (tests/data/village_cases.json, tools/villages.html): the page
// has its own copy of Villages.h's reader and writer, Economy.h's stock and payout, the territory book's
// lines, the capture's lines and the campaign's tally, and this table is what keeps the two the same. The
// same file is run by the page itself (tools/villages.html?test). Every village in it is made up.
//
// Each case is {"kind", "name", its inputs, "expect": [lines]}: both sides turn their answer into the
// same plain lines and compare them. `--print` writes every case's lines as JSON instead of checking
// them, to fill in a new case (read them before you keep them, then run the page's tests too).
//   build\bin\village_cases_selftest.exe [--print]

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "game/Campaign.h"
#include "game/Economy.h"
#include "game/KiLevel.h"
#include "game/Territory.h"
#include "game/Villages.h"
#include "game/VillagesCapture.h"
#include "launcher/Json.h"

namespace {

using namespace tsv::villages;
namespace eco = tsv::economy;
namespace cap = tsv::villages::capture;
namespace ter = tsv::territory;
using tsv::json::Value;
using Lines = std::vector<std::string>;

std::string YesNo(bool b) { return b ? "yes" : "no"; }

void SplitInto(Lines* out, const std::string& prefix, const std::string& text) {
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        out->push_back(prefix + text.substr(start, end - start));
        start = end + 1;
    }
}

const char* TroubleName(Trouble k) {
    switch (k) {
        case Trouble::Unreadable: return "unreadable";
        case Trouble::BadValue: return "bad value";
        case Trouble::UnknownWord: return "unknown word";
        case Trouble::Duplicate: return "duplicate";
        case Trouble::Repeated: return "repeated";
    }
    return "?";
}

Lines RunParse(const Value& c) {
    const Table t = Parse(c["text"].text);
    Lines out;
    for (const Village& v : t.villages) {
        out.push_back("village " + IdText(v.id) + " name=\"" + v.name + "\" region=" + (v.hasRegion ? RegionWord(v.region) : "-") +
                      " trade=" + (v.hasTrade ? eco::TradeName(v.trade) : "-") + " roles=" + (v.hasRoles ? RolesText(v.roles) : "-") +
                      " cap=" + (v.hasCap ? std::to_string(v.capHours) : "-") + " on=" + (v.hasOn ? YesNo(v.on) : "-") +
                      " line=" + std::to_string(v.line));
    }
    for (const Vendor& v : t.vendors) {
        out.push_back("vendor " + IdText(v.village) + " role=" + RoleWord(v.role) + " spot=" +
                      (v.hasSpot ? FloatText(v.x) + "," + FloatText(v.y) + "," + FloatText(v.z) : "-") +
                      " yaw=" + (v.hasYaw ? FloatText(v.yaw) : "-") + " look=" + (v.look.empty() ? "-" : v.look) +
                      " tag=" + (v.tag.empty() ? "-" : v.tag) + " on=" + (v.hasOn ? YesNo(v.on) : "-") +
                      " line=" + std::to_string(v.line));
    }
    for (const Problem& p : t.problems) out.push_back(std::string(TroubleName(p.kind)) + ": " + ProblemLine(p));
    out.push_back("lines " + std::to_string(t.lines));
    SplitInto(&out, "> ", Write(t));
    return out;
}

Lines RunNumber(const Value& c) {
    float f = 0.0f;
    return {NumberFrom(c["text"].text, &f) ? FloatText(f) : "-"};
}

Lines RunDesign(const Value& c) {
    const Table t = Parse(c["text"].text);
    Lines out;
    tsv::kilevel::Region at = tsv::kilevel::Region::Izuhara;
    RegionFrom(c["region"].text, &at);
    for (const Value& v : c["ids"].items) {
        uint64_t id = 0;
        if (!IdFrom(v.text, &id)) return {"bad id"};
        const Design d = DesignOf(t, id, at);
        out.push_back(IdText(id) + " " + RegionWord(d.region) + " " + eco::TradeName(d.trade) + " " + RolesText(d.roles) + " " +
                      std::to_string(d.capHours) + "h " + (d.on ? "on" : "off") + (d.fromFile ? " file" : " default"));
    }
    return out;
}

bool PhaseFrom(const std::string& name, ter::Phase* out) {
    for (int i = 0; i < ter::kPhases; ++i) {
        if (name == ter::PhaseName(static_cast<ter::Phase>(i))) {
            *out = static_cast<ter::Phase>(i);
            return true;
        }
    }
    return false;
}

uint64_t Big(const Value& v) { return std::strtoull(v.text.c_str(), nullptr, 10); }

// One village's numbers now: a step of production, the time until it is full, and what waits.
Lines RunEconomy(const Value& c) {
    ter::Phase p = ter::Phase::Held;
    eco::VillagePlan plan;
    if (!PhaseFrom(c["phase"].text, &p) || !TradeFrom(c["trade"].text, &plan.trade)) return {"bad case"};
    plan.capHours = std::atoi(c["cap"].text.c_str());
    plan.on = c["on"].IsTrue();
    const int forts = std::atoi(c["fortresses"].text.c_str());
    const float plunder = std::strtof(c["plunder"].text.c_str(), nullptr);
    const uint64_t stock = Big(c["stock"]);
    const eco::Accrual a = eco::Accrue(stock, Big(c["elapsed"]), p, forts, plan);
    uint64_t raid = stock;
    return {"rate " + std::to_string(plan.on ? eco::RatePermille(p, forts) : 0),
            "accrue " + std::to_string(a.stockMs) + " +" + std::to_string(a.addedMs) + " full=" + YesNo(a.full),
            "to full " + std::to_string(eco::MsToFull(stock, p, forts, plan)),
            "waiting " + tsv::forge::CostText(eco::Waiting(stock, plan, plunder)),
            "raid held " + tsv::forge::CostText(eco::RaidHeld(&raid, plan, plunder).items)};
}

Lines RunBook(const Value& c) {
    ter::Book book;
    const int skipped = book.Load(c["text"].text);
    Lines out;
    for (const ter::Place& p : book.Snapshot()) {
        out.push_back(IdText(p.id) + " " + ter::PhaseName(ter::PhaseOf(p)) + " fort=" + std::to_string(p.fort) + " stock=" +
                      std::to_string(p.stockMs) + " heat=" + std::to_string(p.heatMilli) + " visit=" + std::to_string(p.lastVisitMs));
    }
    out.push_back("skipped " + std::to_string(skipped));
    return out;
}

Lines RunCapture(const Value& c) {
    Lines out;
    SplitInto(&out, "", cap::Write(cap::Parse(c["text"].text)).substr(std::strlen(cap::kHeader)));
    return out;
}

Lines RunTally(const Value& c) {
    const cap::Capture seen = cap::Parse(c["capture"].text);
    ter::Book book;
    for (const cap::Place& s : seen.places) {
        ter::Place p;
        p.id = s.id;
        p.kind = s.fortress ? ter::Kind::Fortress : ter::Kind::Village;
        p.x = s.at.x;
        p.y = s.at.y;
        p.z = s.at.z;
        book.Know(p);
    }
    book.Load(c["book"].text);
    tsv::kilevel::Config borders;
    if (seen.hasBorders) {
        borders.borderM[0] = seen.borderM[0];
        borders.borderM[1] = seen.borderM[1];
    }
    Lines out;
    for (const tsv::kilevel::Region r : tsv::campaign::kOrder) {
        const tsv::campaign::Tally t = tsv::campaign::TallyRegion(book.Snapshot(), borders, r);
        out.push_back(std::string(RegionWord(r)) + " villages " + std::to_string(t.villagesFree) + "/" + std::to_string(t.villages) +
                      " fortresses " + std::to_string(t.fortressesFree) + "/" + std::to_string(t.fortresses) + " retaken " +
                      std::to_string(t.retaken) + " liberated=" + YesNo(tsv::campaign::Liberated(t)));
    }
    return out;
}

std::string JsonText(const std::string& s) {
    std::string out = "\"";
    for (const char ch : s) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (ch == '"' || ch == '\\') {
            out += '\\';
            out += ch;
        } else if (u < 0x20) {
            char b[8];
            std::snprintf(b, sizeof(b), "\\u%04x", u);
            out += b;
        } else {
            out += ch;
        }
    }
    return out + "\"";
}

}  // namespace

int main(int argc, char** argv) {
    const bool print = argc > 1 && std::strcmp(argv[1], "--print") == 0;
    std::ifstream f(TSUSHIMAVR_SOURCE_DIR "/tests/data/village_cases.json", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    Value root;
    std::string error;
    tsv::json::Parser parser;
    if (!parser.Parse(text, &root, &error) || !root["cases"].IsArray() || root["cases"].items.empty()) {
        std::printf("FAIL tests/data/village_cases.json: %s\n", error.empty() ? "no cases" : error.c_str());
        return 1;
    }
    int checks = 0, failures = 0;
    for (const Value& c : root["cases"].items) {
        const std::string& kind = c["kind"].text;
        Lines got;
        bool known = true;
        if (kind == "parse") got = RunParse(c);
        else if (kind == "number") got = RunNumber(c);
        else if (kind == "design") got = RunDesign(c);
        else if (kind == "economy") got = RunEconomy(c);
        else if (kind == "book") got = RunBook(c);
        else if (kind == "capture") got = RunCapture(c);
        else if (kind == "tally") got = RunTally(c);
        else known = false;
        if (print) {
            std::string line = "[" + JsonText(c["name"].text);
            for (const std::string& l : got) line += "," + JsonText(l);
            std::printf("%s]\n", line.c_str());
            continue;
        }
        const std::vector<Value>& want = c["expect"].items;
        ++checks;
        bool ok = known && c["expect"].IsArray() && want.size() == got.size();
        for (size_t i = 0; ok && i < got.size(); ++i) ok = got[i] == want[i].text;
        if (ok) continue;
        ++failures;
        std::printf("FAIL %s: %s%s\n", kind.c_str(), c["name"].text.c_str(), known ? "" : " (unknown kind)");
        for (size_t i = 0; i < got.size() || i < want.size(); ++i) {
            const std::string g = i < got.size() ? got[i] : "(nothing)", w = i < want.size() ? want[i].text : "(nothing)";
            if (g != w) std::printf("  got  %s\n  want %s\n", g.c_str(), w.c_str());
        }
    }
    if (!print) std::printf("village_cases_selftest: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
