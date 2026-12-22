#pragma once

// The VR menu's art (the owner, 2026-12-18: "We need artwork in our VR menu in game for everything
// cause it's too much text and We need images to make it feel more complete. Let's iterate on the
// menu polish."): a header painting per page, an icon per button, row and known line, a plate for
// the thing a page is about (a jutsu, a piece of gear), rarity frames.
//
// The pictures are the mod's own, painted in sumi-e by tools/menu_art_bake.py (light ink on the
// menu's dark panel, a vermilion accent) and baked into game/MenuArtData.h: one byte a pixel (5 bits
// of ink, 3 of accent), run-length coded, base64. No game image is in them or read by them.
//
// The Library (one per menu, kept by menuink::Painter) decodes the blob once, and keeps each
// picture it is asked for at the size and tint asked (area-averaged down from the baked size,
// tinted into premultiplied pixels), so a page change costs a few blits (menu_ink_selftest times
// it). The names a page's rows, lines and buttons get (RowIcon, LineIcon, PageIcon, HeaderOf) are
// here too, pure: menu_ink_selftest checks that every name they give is a picture.

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "debug/DebugPanel.h"
#include "game/MenuArtData.h"

namespace tsv::menuart {

namespace dp = tsv::debugpanel;

// --- The blob ---------------------------------------------------------------------------------------

inline int Base64Value(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;  // '=' and anything else
}

// The runs of every picture (kChunks decoded), made once.
inline const std::vector<uint8_t>& Blob() {
    static const std::vector<uint8_t> blob = [] {
        std::vector<uint8_t> out;
        out.reserve(data::kBlobSize);
        uint32_t acc = 0;
        int bits = 0;
        for (int i = 0; i < data::kChunkCount; ++i) {
            for (const char* p = data::kChunks[i]; *p; ++p) {
                const int v = Base64Value(*p);
                if (v < 0) continue;
                acc = (acc << 6) | static_cast<uint32_t>(v);
                bits += 6;
                if (bits >= 8) {
                    bits -= 8;
                    out.push_back(static_cast<uint8_t>((acc >> bits) & 0xFFu));
                }
            }
        }
        return out;
    }();
    return blob;
}

inline const data::Picture* Find(const std::string& name) {
    if (name.empty()) return nullptr;
    for (const data::Picture& p : data::kPictures) {
        if (name == p.name) return &p;
    }
    return nullptr;
}

inline bool Has(const std::string& name) { return Find(name) != nullptr; }

// A picture's bytes (w * h, 5 bits ink then 3 accent), from its runs. False: the runs do not fill
// it exactly (a bad bake), and `out` is left empty.
inline bool Bytes(const data::Picture& p, std::vector<uint8_t>* out) {
    out->clear();
    const std::vector<uint8_t>& blob = Blob();
    const size_t want = static_cast<size_t>(p.w) * static_cast<size_t>(p.h);
    if (static_cast<size_t>(p.offset) + p.size > blob.size() || (p.size & 1u)) return false;
    out->reserve(want);
    for (uint32_t i = 0; i < p.size; i += 2) {
        const uint8_t count = blob[p.offset + i], value = blob[p.offset + i + 1];
        if (out->size() + count > want) {
            out->clear();
            return false;
        }
        out->insert(out->end(), count, value);
    }
    if (out->size() != want) {
        out->clear();
        return false;
    }
    return true;
}

// --- Tints ------------------------------------------------------------------------------------------

// The ink's colour and the accent's, and how strong the whole is.
struct Tint {
    dp::Rgba ink{244, 236, 220, 255};    // bannerart::kPaper
    dp::Rgba accent{206, 52, 36, 255};   // vermilion
    float alpha = 1.0f;
    uint32_t Key() const {
        const uint32_t a = static_cast<uint32_t>(alpha * 255.0f + 0.5f);
        return (static_cast<uint32_t>(ink.r) * 31u + ink.g) * 31u + ink.b + (static_cast<uint32_t>(accent.r) << 8) +
               (static_cast<uint32_t>(accent.g) << 16) + (static_cast<uint32_t>(accent.b) << 24) + a * 0x9E3779B1u;
    }
};

inline constexpr Tint kPlain{};
// A greyed button's, a locked thing's: the menu's dim ink, a dull accent.
inline constexpr Tint kGrey{{156, 134, 122, 255}, {120, 70, 60, 255}, 0.7f};
// The header paintings: quieter than the words before them.
inline constexpr Tint kHeader{{232, 222, 204, 255}, {206, 52, 36, 255}, 0.78f};

// The rarities' colours (Gear.h Rarity: Common, Uncommon, Rare, Epic, Legendary), for their frames
// and the plate's accent.
inline constexpr dp::Rgba kRarity[5] = {
    {196, 188, 176, 255}, {120, 186, 104, 255}, {92, 150, 222, 255}, {176, 112, 214, 255}, {232, 178, 72, 255}};
inline constexpr const char* kRarityName[5] = {"Common", "Uncommon", "Rare", "Epic", "Legendary"};

inline dp::Rgba RarityColour(int r) { return kRarity[r < 0 ? 0 : r > 4 ? 4 : r]; }

// --- Scaling ----------------------------------------------------------------------------------------

// `src` (sw x sh floats) area-averaged to dw x dh (down or the same; up repeats).
inline void Resample(const std::vector<float>& src, int sw, int sh, int dw, int dh, std::vector<float>* out) {
    // Across, then down: each output pixel the mean of the input it covers (partial pixels weighed).
    const auto pass = [](const std::vector<float>& in, int n, int lines, int m, bool across, std::vector<float>* o) {
        // `in` has `lines` lines of `n` along the axis resized to `m`.
        o->assign(static_cast<size_t>(m) * static_cast<size_t>(lines), 0.0f);
        const double scale = static_cast<double>(n) / static_cast<double>(m);
        for (int j = 0; j < m; ++j) {
            const double a = j * scale, b = (j + 1) * scale;
            const int i0 = static_cast<int>(a), i1 = std::min(n - 1, static_cast<int>(b - 1e-9));
            for (int line = 0; line < lines; ++line) {
                double sum = 0.0;
                for (int i = i0; i <= i1; ++i) {
                    const double lo = std::max(a, static_cast<double>(i)), hi = std::min(b, static_cast<double>(i + 1));
                    const size_t at = across ? static_cast<size_t>(line) * n + i : static_cast<size_t>(i) * lines + line;
                    sum += in[at] * (hi - lo);
                }
                const size_t to = across ? static_cast<size_t>(line) * m + j : static_cast<size_t>(j) * lines + line;
                (*o)[to] = static_cast<float>(sum / (b - a));
            }
        }
    };
    std::vector<float> mid;
    pass(src, sw, sh, dw, true, &mid);    // sh lines of dw
    pass(mid, sh, dw, dh, false, out);    // dh lines of dw
}

// --- The library ------------------------------------------------------------------------------------

class Library {
public:
    // Picture `name` at w x h (its own size when 0), tinted: premultiplied, ready for a blit. Null: no
    // such picture (or a bad bake). The pointer holds until kMostKept newer pictures were made.
    const dp::Canvas* Get(const std::string& name, int w, int h, const Tint& tint, bool bgra) {
        const data::Picture* p = Find(name);
        if (!p) return nullptr;
        if (w <= 0) w = p->w;
        if (h <= 0) h = p->h;
        const uint32_t key = tint.Key();
        for (const std::unique_ptr<Kept>& k : kept_) {
            if (k->pic == p && k->w == w && k->h == h && k->tint == key && k->art.bgra == bgra) {
                k->used = ++clock_;
                return &k->art;
            }
        }
        std::vector<uint8_t> bytes;
        if (!Bytes(*p, &bytes)) return nullptr;
        ++decodes_;
        const size_t n = bytes.size();
        std::vector<float> ink(n), acc(n);
        for (size_t i = 0; i < n; ++i) {
            ink[i] = static_cast<float>(bytes[i] >> 3) / 31.0f;
            acc[i] = static_cast<float>(bytes[i] & 7u) / 7.0f;
        }
        if (w != p->w || h != p->h) {
            std::vector<float> a, b;
            Resample(ink, p->w, p->h, w, h, &a);
            Resample(acc, p->w, p->h, w, h, &b);
            ink.swap(a);
            acc.swap(b);
        }
        auto kept = std::make_unique<Kept>();
        Kept& k = *kept;
        k.pic = p;
        k.w = w;
        k.h = h;
        k.tint = key;
        k.used = ++clock_;
        k.art = dp::Canvas(w, h, bgra);
        for (size_t i = 0; i < static_cast<size_t>(w) * static_cast<size_t>(h); ++i) {
            const float ai = std::clamp(ink[i], 0.0f, 1.0f) * tint.alpha;
            const float aa = std::clamp(acc[i], 0.0f, 1.0f) * tint.alpha;
            const float alpha = aa + ai * (1.0f - aa);
            if (alpha <= 0.002f) continue;
            // Premultiplied: the accent over the ink.
            const float r = tint.accent.r * aa + tint.ink.r * ai * (1.0f - aa);
            const float g = tint.accent.g * aa + tint.ink.g * ai * (1.0f - aa);
            const float b = tint.accent.b * aa + tint.ink.b * ai * (1.0f - aa);
            const auto byte = [](float v) { return static_cast<uint32_t>(std::clamp(v, 0.0f, 255.0f) + 0.5f); };
            const uint32_t A = byte(alpha * 255.0f);
            const uint32_t R = std::min(byte(r), A), G = std::min(byte(g), A), B = std::min(byte(b), A);
            k.art.pixels[i] = bgra ? (B | (G << 8) | (R << 16) | (A << 24)) : (R | (G << 8) | (B << 16) | (A << 24));
        }
        if (kept_.size() >= kMostKept) {
            size_t oldest = 0;
            for (size_t i = 1; i < kept_.size(); ++i) {
                if (kept_[i]->used < kept_[oldest]->used) oldest = i;
            }
            kept_.erase(kept_.begin() + static_cast<long>(oldest));
        }
        kept_.push_back(std::move(kept));
        return &kept_.back()->art;
    }

    int decodes() const { return decodes_; }
    size_t kept() const { return kept_.size(); }
    // The kept pictures' pixels, in bytes.
    size_t bytes() const {
        size_t b = 0;
        for (const std::unique_ptr<Kept>& k : kept_) b += k->art.pixels.size() * sizeof(uint32_t);
        return b;
    }

    static constexpr size_t kMostKept = 96;

private:
    struct Kept {
        const data::Picture* pic = nullptr;
        int w = 0, h = 0;
        uint32_t tint = 0;
        uint64_t used = 0;
        dp::Canvas art;
    };
    std::vector<std::unique_ptr<Kept>> kept_;  // each where it was made: a picture handed out stays put
                                               // until it is the oldest past the cap
    uint64_t clock_ = 0;
    int decodes_ = 0;
};

// --- Drawing ----------------------------------------------------------------------------------------

// Premultiplied `src` over `c` at (x0, y0) (as menuink::Blit; here so the art needs no MenuInk).
inline void Over(dp::Canvas* c, const dp::Canvas& src, int x0, int y0) {
    for (int y = 0; y < src.height; ++y) {
        const int cy = y0 + y;
        if (cy < 0 || cy >= c->height) continue;
        const uint32_t* s = &src.pixels[static_cast<size_t>(y) * static_cast<size_t>(src.width)];
        uint32_t* d = &c->pixels[static_cast<size_t>(cy) * static_cast<size_t>(c->width)];
        for (int x = 0; x < src.width; ++x) {
            const int cx = x0 + x;
            const uint32_t v = s[x];
            if (!v || cx < 0 || cx >= c->width) continue;
            const uint32_t keep = 255u - (v >> 24);
            if (keep == 0) {
                d[cx] = v;
                continue;
            }
            const uint32_t o = d[cx];
            const uint32_t rb = (((o & 0x00FF00FFu) * keep) >> 8) & 0x00FF00FFu;
            const uint32_t ga = ((((o >> 8) & 0x00FF00FFu) * keep) >> 8) & 0x00FF00FFu;
            d[cx] = v + (rb | (ga << 8));
        }
    }
}

// Picture `name` at (x, y), w x h (0: its own size). False: no such picture (nothing drawn).
inline bool Draw(dp::Canvas* c, Library* lib, const std::string& name, int x, int y, int w, int h,
                 const Tint& tint = kPlain) {
    if (!lib) return false;
    const dp::Canvas* art = lib->Get(name, w, h, tint, c->bgra);
    if (!art) return false;
    Over(c, *art, x, y);
    return true;
}

// A rarity's frame round a plate: four brush corners in its colour, a faint wash of it behind.
inline void Frame(dp::Canvas* c, int x, int y, int size, int rarity) {
    const dp::Rgba col = RarityColour(rarity);
    const uint32_t wash = c->Pack(col, 0.10f + 0.03f * static_cast<float>(rarity < 0 ? 0 : rarity));
    const uint32_t line = c->Pack(col, 0.95f);
    for (int yy = y + 3; yy < y + size - 3; ++yy) {
        for (int xx = x + 3; xx < x + size - 3; ++xx) {
            if (xx < 0 || yy < 0 || xx >= c->width || yy >= c->height) continue;
            uint32_t& d = c->pixels[static_cast<size_t>(yy) * c->width + xx];
            const uint32_t keep = 255u - (wash >> 24);
            const uint32_t rb = (((d & 0x00FF00FFu) * keep) >> 8) & 0x00FF00FFu;
            const uint32_t ga = ((((d >> 8) & 0x00FF00FFu) * keep) >> 8) & 0x00FF00FFu;
            d = wash + (rb | (ga << 8));
        }
    }
    const int arm = size / 4, t = 3;
    for (int k = 0; k < t; ++k) {
        for (int i = 0; i < arm; ++i) {
            c->Set(x + i, y + k, line);
            c->Set(x + k, y + i, line);
            c->Set(x + size - 1 - i, y + k, line);
            c->Set(x + size - 1 - k, y + i, line);
            c->Set(x + i, y + size - 1 - k, line);
            c->Set(x + k, y + size - 1 - i, line);
            c->Set(x + size - 1 - i, y + size - 1 - k, line);
            c->Set(x + size - 1 - k, y + size - 1 - i, line);
        }
    }
}

// --- What gets which picture --------------------------------------------------------------------------

// A page's header painting by its seal's page name (MenuInk.h SealOfPage's names): "" none.
inline std::string HeaderOf(const std::string& page) {
    struct Map {
        const char* page;
        const char* art;
    };
    static const Map kMap[] = {
        {"Paused", "head_paused"},       {"Inventory", "head_inventory"}, {"War", "head_war"},
        {"Equipment", "head_equipment"}, {"Samurai", "head_samurai"},     {"Settings", "head_settings"},
        {"Jutsu", "head_jutsu"},         {"Training", "head_training"},   {"Quit", "head_quit"},
        {"Talk", "head_talk"},
    };
    for (const Map& m : kMap) {
        if (page == m.page) return m.art;
    }
    return "";
}

// A page's icon (the first page's right column, a link to it).
inline std::string PageIcon(const std::string& page) {
    struct Map {
        const char* page;
        const char* art;
    };
    static const Map kMap[] = {
        {"Inventory", "satchel"}, {"War", "war"},           {"Equipment", "armour"}, {"Samurai", "samurai"},
        {"Settings", "settings"}, {"Jutsu", "seal"},        {"Training", "dummy"},   {"Skills", "seal"},
        {"Talk", "talk"},
    };
    for (const Map& m : kMap) {
        if (page == m.page) return m.art;
    }
    return "";
}

namespace detail {
inline bool Starts(const std::string& s, const char* prefix) { return s.rfind(prefix, 0) == 0; }
inline std::string After(const std::string& s, const char* prefix) { return s.substr(std::strlen(prefix)); }
inline std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    return s;
}
}  // namespace detail

// A row's icon by its id (the pages' own words: SkillTree.h, InGameMenuEquipment.h,
// InGameMenuInventory.h, SamuraiCreator.h, WarTable.h, TrainingYardGame.cpp, HeadTracking.cpp's
// Settings) and, past those, its label's word. "" none. A page that knows better sets PageRow::icon.
inline std::string RowIcon(const std::string& id, const std::string& label) {
    using detail::After;
    using detail::Starts;
    struct Map {
        const char* id;
        const char* art;
    };
    // Whole ids.
    static const Map kIds[] = {
        {"loadout", "loadout"},       {"respec", "respec"},        {"more", "more"},
        {"next", "next"},             {"back", "previous"},            {"confirm", "done"},
        {"done", "done"},             {"card_done", "done"},       {"reset", "reset"},
        {"clear", "reset"},           {"sort", "sort"},            {"view:head", "head"},
        {"view:main", "previous"},        {"view:map", "previous"},        {"view:inventory", "satchel"},
        {"view:take off", "worn"},    {"view:worn", "previous"},       {"view:gadgets & ammo", "gadgets"},
        {"view:materials", "materials"}, {"view:the game's gear", "weapons"}, {"view:tales", "tales"},
        {"view:loadouts", "loadouts"}, {"zone:mark", "mark"},      {"fort:level", "fortify"},
        {"fort:won", "win"},          {"start", "start"},          {"leave", "leave"},
        {"spar", "spar"},             {"guide", "controls"},       {"debug", "debug"},
        {"card", "tips"},             {"dir:forward", "next"},     {"dir:back", "previous"},
        {"tip:forward", "next"},      {"tip:back", "previous"},        {"hand:L", "clap"},
        {"hand:R", "clap"},           {"hand:B", "clap"},          {"hand:T", "clap"},
        {"link:Equipment", "armour"}, {"tip:in", "tip_in"},        {"tip:out", "tip_out"},
        {"list", "previous"},         {"spirit:rise", "rise"},
    };
    for (const Map& m : kIds) {
        if (id == m.id) return m.art;
    }
    // Ids with a value after their word.
    if (Starts(id, "node:") || Starts(id, "replace:") || Starts(id, "pick:")) {
        const std::string n = Starts(id, "node:") ? After(id, "node:") : Starts(id, "pick:") ? After(id, "pick:")
                                                                                           : After(id, "replace:");
        return Has(n) ? n : std::string("seal");
    }
    if (Starts(id, "takeoff:")) return "unequip";
    if (Starts(id, "school:")) return "school_" + After(id, "school:");
    if (Starts(id, "learn:")) return "learn";
    if (Starts(id, "equip:") || Starts(id, "swap:") || Starts(id, "wear:")) return "equip";
    if (Starts(id, "unequip:") || Starts(id, "stash:")) return "unequip";
    if (Starts(id, "signs:")) return "seal";
    if (Starts(id, "clap:")) return "clap";
    if (Starts(id, "seal:")) return "fist";
    if (Starts(id, "reset:")) return "reset";
    if (Starts(id, "drop:")) return "drop";
    if (Starts(id, "group:")) return After(id, "group:");
    if (Starts(id, "tale:")) return "tales";
    if (Starts(id, "class:")) {
        const std::string c = "class_" + detail::Lower(After(id, "class:"));
        return Has(c) ? c : std::string("loadouts");
    }
    if (Starts(id, "next:")) {  // the Samurai page's rows (SamuraiCreator.h RowKey)
        const std::string k = After(id, "next:");
        if (k == "look") return "armour";
        if (k == "sounds") return "sounds";
        if (k == "her_hair") return "hair";
        if (k == "brow") return "head";
        return Has(k) ? k : std::string();
    }
    if (Starts(id, "link:")) {
        const std::string page = After(id, "link:");
        if (page.empty()) return "";
        if (page == "Loadout" || page.find("oadout") != std::string::npos) return "loadout";
        return PageIcon(page);
    }
    if (Starts(id, "open:")) return "";  // a piece: its page sets the icon (its kind)
    // The label's word.
    if (label == "Back") return "previous";
    if (label == "Next" || Starts(label, "Next (")) return "next";
    if (label == "More") return "more";
    return "";
}

// A line's icon by its first words before ": " (the Equipment page's paper doll, the Samurai page's
// look, a jutsu's cost and signs). "" none.
inline std::string LineIcon(const std::string& line) {
    struct Map {
        const char* head;
        const char* art;
    };
    static const Map kHeads[] = {
        {"Katana", "katana"},     {"Tanto", "tanto"},       {"Bow", "bow"},           {"Back", "back"},
        {"Head", "helmet"},       {"Helmet", "helmet"},     {"Mask", "mask"},         {"Half mask", "half_mask"},
        {"Armour", "armour"},     {"Belt", "belt"},         {"Charms", "charm"},      {"Charm 1", "charm"},
        {"Charm 2", "charm"},     {"Charm 3", "charm"},     {"Ghost weapon 1", "gadgets"},
        {"Ghost weapon 2", "gadgets"}, {"Look", "armour"},  {"Hair", "hair"},         {"Beard", "beard"},
        {"Band", "band"},         {"Face", "head"},         {"Voice", "sounds"},      {"Satchel", "satchel"},
        {"Worn", "worn"},         {"Stats", "ki"},          {"Perk", "perk"},         {"Cost", "ki"},
        {"Clap (both hands)", "clap"}, {"Seal (one fist)", "fist"}, {"Clap", "clap"}, {"Seal", "fist"},
        {"Pieces", "worn"},       {"Carried", "back"},      {"Loadout", "loadouts"},  {"Upgrades", "fortify"},
        {"Two hands", "clap"},    {"One hand", "fist"},     {"Source", "drop"},       {"Now", "ki"},
    };
    const size_t colon = line.find(": ");
    if (colon != std::string::npos && colon > 0) {
        const std::string head = line.substr(0, colon);
        for (const Map& m : kHeads) {
            if (head == m.head) return m.art;
        }
    }
    if (detail::Starts(line, "Supplies ")) return "supplies";
    if (detail::Starts(line, "Tama ") || detail::Starts(line, "Tama:")) return "tama";
    return "";
}

// The boot menu's (VrMainMenuPanel.h) buttons by their word, its pages' paintings by their seal.
inline std::string BootIcon(const std::string& word) {
    struct Map {
        const char* word;
        const char* art;
    };
    static const Map kMap[] = {
        {"Continue", "resume"}, {"Load", "load"},         {"New", "new"},           {"Fresh", "fresh"},
        {"Training", "dummy"},  {"Settings", "settings"}, {"Recalibrate", "recalibrate"}, {"Quit", "quit"},
        {"Back", "previous"},   {"Yes", "done"},          {"No", "previous"},
    };
    for (const Map& m : kMap) {
        if (word == m.word) return m.art;
    }
    return "";
}
inline std::string BootHeader(const std::string& seal) {
    if (seal == "Load") return "head_load";
    if (seal == "New") return "head_new";
    return "head_home";
}
inline constexpr const char* kSaveIcon = "save";
inline constexpr const char* kRealmScene = "scene_realm";

// The first page's own buttons.
inline constexpr const char* kResumeIcon = "resume";
inline constexpr const char* kGameIcon = "game";
inline constexpr const char* kMapIcon = "map";
inline constexpr const char* kQuitIcon = "quit";

}  // namespace tsv::menuart
