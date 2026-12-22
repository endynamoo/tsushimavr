// Offline checks for the samurai creator, its page "Samurai" (src/game/SamuraiCreator.h): the hero meshes' parts,
// the rows and their options, creator.txt, the plan of groups, the class sounds' Wwise ids, the
// page, the save per slot, the preview's view out of the body (its 3/4 orbit, the walk round, the
// VR menu's near stop), and the VR body with every look (the head hide's parts, the rig).
//   build\bin\samurai_creator_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/BodyBridge.h"
#include "game/ClassBank.h"
#include "game/ClassSounds.h"
#include "game/GameSoundLogic.h"
#include "game/InGameMenu.h"
#include "game/LegendsBridge.h"
#include "game/Mushin.h"
#include "game/SamuraiCreator.h"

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

using namespace tsv::creator;
namespace im = tsv::ingamemenu;

const GroupWant* Find(const std::vector<GroupWant>& plan, const char* mesh) {
    for (const GroupWant& g : plan) {
        if (g.mesh == mesh) return &g;
    }
    return nullptr;
}

bool Near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) <= eps; }

void Meshes() {
    int parts[8] = {};
    for (int i = 0; i < kHeroMeshCount; ++i) ++parts[static_cast<int>(PartOf(kHeroMeshes[i]))];
    Check("meshes: 310 hero meshes (the Adachi base, no group, left out)", kHeroMeshCount == 310);
    Check("meshes: the heroine's face, 6 brows and 10 hairs", kHeroineMeshCount == 17);
    Check("meshes: 19 hairs (the beard apart)", parts[static_cast<int>(Part::Hair)] == 19);
    Check("meshes: one beard", parts[static_cast<int>(Part::Beard)] == 1);
    Check("meshes: the body's own never a row's", parts[static_cast<int>(Part::Body)] >= 16);
    Check("meshes: masks and head pieces found", parts[static_cast<int>(Part::Mask)] > 20 &&
                                                     parts[static_cast<int>(Part::Head)] > 30);
    Check("meshes: an outfit", parts[static_cast<int>(Part::Outfit)] > 100);
    Check("part: the face is the body's", PartOf("hero_head") == Part::Body);
    Check("part: a helmet", PartOf("hero_samurai_helmet_rank_5_legends") == Part::Head);
    Check("part: a straw hat", PartOf("hero_samurai_ronin_straw_hat1") == Part::Head);
    Check("part: a mask's hair is hair", PartOf("hero_mask_kitsune_hair") == Part::Hair);
    Check("part: a mask", PartOf("hero_oni_mask_03") == Part::Mask && PartOf("oni_mask_03") == Part::Mask);
    Check("part: the Ash armour is an outfit", PartOf("hero_samurai_armor_legends_ash") == Part::Outfit);
    Check("part: the hakama is an outfit (not a hat)", PartOf("hero_off_battle_hakama") == Part::Outfit);
    Check("part: the flashback costume a prop", PartOf("hero_youngjin_costume") == Part::Prop);
    // Every option's meshes are the hero's, in the part its row is for.
    bool known = true, parted = true;
    for (int r = 0; r < kRows; ++r) {
        const Options o = OptionsOf(static_cast<Row>(r));
        for (int i = 0; i < o.count; ++i) {
            for (const std::string& m : detail::Words(o.list[i].meshes)) {
                bool found = false;
                if (HeroineRow(static_cast<Row>(r))) {
                    for (int k = 0; k < kHeroineMeshCount; ++k) found = found || m == kHeroineMeshes[k];
                } else {
                    for (int k = 0; k < kHeroMeshCount; ++k) found = found || m == kHeroMeshes[k];
                }
                if (!found) {
                    known = false;
                    std::printf("  not a hero mesh: %s\n", m.c_str());
                }
                const Part p = PartOf(m);
                const Row row = static_cast<Row>(r);
                // A look is outfit pieces (and the body's own for a bare-skinned one); a beard
                // option the beard or a half mask with a beard; a helmet a head piece.
                if ((row == Row::Hair && p != Part::Hair) || (row == Row::Mask && p != Part::Mask) ||
                    (row == Row::Look && p != Part::Outfit && p != Part::Body) ||
                    (row == Row::Beard && p != Part::Beard && p != Part::Mask) ||
                    (row == Row::Helmet && p != Part::Head) || (row == Row::Band && p != Part::Head) ||
                    (row == Row::Brow && p != Part::Brow) || (row == Row::HerHair && p != Part::Hair)) {
                    parted = false;
                    std::printf("  %s in row %s is a %s\n", m.c_str(), RowKey(row), PartName(p));
                }
            }
        }
    }
    Check("options: every mesh is the hero's (her rows: the heroine's)", known);
    Check("options: every mesh in its row's part", parted);
    // The Legends Oni masks: bout 354 asked for `hero_oni_mask_0N` (their meshes' names), not on the
    // model; their groups are `oni_mask_0N_grp` (hero.xpps' group index, research section 9). No
    // option asks for the old names; the Mask row shows the five by their groups' names.
    bool oldOni = false;
    for (int r = 0; r < kRows; ++r) {
        const Options o = OptionsOf(static_cast<Row>(r));
        for (int i = 0; i < o.count; ++i) oldOni = oldOni || std::string(o.list[i].meshes).find("hero_oni_mask") != std::string::npos;
    }
    Check("options: no Oni mask by its mesh's name (not a group of the model)", !oldOni);
    bool oniByGroup = true;
    for (int n = 1; n <= 5; ++n) {
        char key[8], mesh[16];
        std::snprintf(key, sizeof(key), "oni_%d", n);
        std::snprintf(mesh, sizeof(mesh), "oni_mask_0%d", n);
        const int at = OptionIndex(Row::Mask, key);
        oniByGroup = oniByGroup && at > 0 && std::string(kMasks[at].meshes) == mesh && PartOf(mesh) == Part::Mask &&
                     HeadHideOf(mesh) == HideAs::Mask;
    }
    Check("options: the five Oni masks by their groups' names, masks to the rows and the head hide", oniByGroup);
    Check("options: the Oni masks' groups hash as the package has them",
          GroupHash("oni_mask_01") == tsv::appearance::NameHash("oni_mask_01_grp") &&
              GroupHash("oni_mask_01") != tsv::appearance::NameHash("hero_oni_mask_01_grp"));
    // Only the bare-skinned look shows the body's own groups.
    int bare = 0;
    for (const Option& o : kLooks) {
        for (const std::string& m : detail::Words(o.meshes)) {
            if (PartOf(m) == Part::Body) {
                ++bare;
                break;
            }
        }
    }
    Check("options: one bare-skinned look (the body shown)", bare == 1);
    // Every outfit set the hero's model carries is offered: each outfit family's mesh is in a look.
    int outfit = 0, offered = 0;
    for (int k = 0; k < kHeroMeshCount; ++k) {
        if (PartOf(kHeroMeshes[k]) != Part::Outfit) continue;
        ++outfit;
        bool in = false;
        for (const Option& o : kLooks) {
            for (const std::string& m : detail::Words(o.meshes)) in = in || m == kHeroMeshes[k];
        }
        if (in) {
            ++offered;
        } else {
            std::printf("  outfit piece in no look: %s\n", kHeroMeshes[k]);
        }
    }
    // Not offered: the two Ghost cloaks without the sword (the `_withsword` ones are) and the Broken
    // armour's animated shoulder (`_anim`, very likely the prologue's scene piece).
    Check("options: every outfit piece is in a look (but two sword-less cloaks and an animated shoulder)",
          outfit - offered == 3);
    // Every head piece and mask in a Helmet or Mask (or Beard) option.
    int head = 0, headOffered = 0;
    for (int k = 0; k < kHeroMeshCount; ++k) {
        const Part part = PartOf(kHeroMeshes[k]);
        if (part != Part::Head && part != Part::Mask) continue;
        ++head;
        bool in = false;
        for (const Row r : {Row::Helmet, Row::Mask, Row::Beard, Row::Band}) {
            const Options o = OptionsOf(r);
            for (int i = 0; i < o.count; ++i) {
                for (const std::string& m : detail::Words(o.list[i].meshes)) in = in || m == kHeroMeshes[k];
            }
        }
        if (in) {
            ++headOffered;
        } else {
            std::printf("  head piece or mask in no option: %s\n", kHeroMeshes[k]);
        }
    }
    // Not offered: the Samurai helmets' two ropes (no helmet of their own named with them).
    Check("options: every head piece and mask is offered (but the two helmet ropes)", head - headOffered == 2);
}

void Rows() {
    Check("rows: 20 hair choices", OptionsOf(Row::Hair).count == 20);
    Check("rows: the looks (the worn armour + 56 sets)", OptionsOf(Row::Look).count == 57);
    Check("rows: the beard On (the game's), Off, and three beard masks", OptionsOf(Row::Beard).count == 5 &&
                                                                         std::string(kBeards[0].label) == "On" &&
                                                                         std::string(kBeards[0].key) == "game" &&
                                                                         std::string(kBeards[kBeardOff].label) == "Off" &&
                                                                         std::string(kBeards[kBeardOff].key) == "hidden");
    bool beardWords = true;
    for (const Option& o : kBeards) beardWords = beardWords && std::string(o.label).find(' ') == std::string::npos;
    Check("rows: the beard's options one word each", beardWords);
    Check("rows: masks (game, none, 36 and the five Oni)", OptionsOf(Row::Mask).count == 43);
    Check("rows: the class sounds (game + 4)", OptionsOf(Row::Sounds).count == 5);
    Check("rows: helmets (game, hidden and 46; the bands moved to Band)", OptionsOf(Row::Helmet).count == 48);
    Check("rows: bands (game, none and 10)", OptionsOf(Row::Band).count == 12);
    Check("rows: the heroine's brows (game + 6) and hairs (game + 10)",
          OptionsOf(Row::Brow).count == 7 && OptionsOf(Row::HerHair).count == 11);
    bool bandGone = true;
    for (const Option& o : kHelmets) bandGone = bandGone && std::string(o.meshes).find("headband") == std::string::npos;
    Check("rows: no headband left in the Helmet row", bandGone);
    // Keys unique within a row; labels short enough for the side column (Row: label, ~21 letters).
    bool unique = true, shortLabels = true;
    for (int r = 0; r < kRows; ++r) {
        const Options o = OptionsOf(static_cast<Row>(r));
        for (int i = 0; i < o.count; ++i) {
            for (int j = i + 1; j < o.count; ++j) unique = unique && std::string(o.list[i].key) != o.list[j].key;
            Look l;
            l.pick[r] = i;
            if (RowLabel(l, static_cast<Row>(r)).size() > 21) {
                shortLabels = false;
                std::printf("  too long: %s\n", RowLabel(l, static_cast<Row>(r)).c_str());
            }
        }
    }
    Check("rows: keys unique", unique);
    // The Jin persona is not in what the player reads (the owner, 2026-12-18): no "Sakai" (his
    // clan's name: "Clan") and no "Jin" in any option's label.
    bool persona = false;
    for (int r = 0; r < kRows; ++r) {
        const Options o = OptionsOf(static_cast<Row>(r));
        for (int i = 0; i < o.count; ++i) {
            const std::string label = o.list[i].label;
            if (label.find("Sakai") != std::string::npos || label.find("Jin") != std::string::npos) persona = true;
        }
    }
    Check("rows: no Sakai or Jin in a label", !persona);
    Check("rows: labels fit the side column", shortLabels);
    // The words a player reads: no he/him/his, no Jin.
    bool neutral = true;
    Look l;
    for (int r = 0; r < kRows; ++r) l.pick[r] = 1;
    const im::PageContent p = Page(l, Config{}, PageState{});
    std::string all = p.title;
    for (const std::string& s : p.lines) all += " " + s;
    for (const im::PageRow& row : p.rows) all += " " + row.label;
    for (const char* bad : {" he ", " him ", " his ", "Jin", " He ", " His "}) {
        if (all.find(bad) != std::string::npos) neutral = false;
    }
    Check("page: gender-neutral words", neutral);
}

// The class sounds' Wwise ids are FNV-1 of their names (GameSoundLogic.h WwiseId).
bool WwiseIdCheck() {
    using tsv::gamesound::WwiseId;
    return WwiseId("hero_outfit") == kHeroOutfit && WwiseId("samurai") == kSoundValues[1] &&
           WwiseId("archer") == kSoundValues[2] && WwiseId("ronin") == kSoundValues[3] &&
           WwiseId("ninja") == kSoundValues[4];
}

void Sounds() {
    Check("sounds: hero_outfit's id", WwiseIdCheck());
}

// The onryō's voice (HeroVoice.h): the game's names, the barks, the swaps, the decisions, the words.
void Voice() {
    namespace hv = tsv::herovoice;
    Check("voice: the hero's speaker hash", hv::kHeroSpeaker == 0x672E5CEull);
    // The game's class voice table +0x1208500 (read from the exe 2026-12-18), archetype order.
    Check("voice: Samurai is the game's shimura", hv::ClassSpeaker(1) == 0x7007D308578Dull);
    Check("voice: Hunter is the game's yuna", hv::ClassSpeaker(2) == 0x780A429ull);
    Check("voice: Ronin is the game's ishikawa", hv::ClassSpeaker(3) == 0x286E9872706B6Dull);
    Check("voice: Assassin is the game's ryuzo", hv::ClassSpeaker(4) == 0x2CA95EE45ull);
    Check("voice: none has no speaker", hv::ClassSpeaker(0) == 0 && hv::ClassSpeaker(5) == 0);
    Check("voice: the row's options are the classes", OptionsOf(Row::Sounds).count == hv::kClassCount);
    Check("voice: the silent speaker is none of them", hv::kSilentSpeaker != hv::kHeroSpeaker &&
                                                           hv::kSilentSpeaker != hv::ClassSpeaker(1));
    // The 98 barks: unique, all b_, the line hash is the game's (b_combat_standoff_initiate's, found in
    // core_common 2026-12-18).
    bool unique = true, barks = true;
    for (int i = 0; i < hv::kHeroBarkCount; ++i) {
        barks = barks && std::string(hv::kHeroBarks[i]).rfind("b_", 0) == 0;
        for (int j = i + 1; j < hv::kHeroBarkCount; ++j) unique = unique && std::string(hv::kHeroBarks[i]) != hv::kHeroBarks[j];
    }
    Check("voice: 98 barks, unique, all b_", hv::kHeroBarkCount == 98 && unique && barks);
    Check("voice: the standoff call's hash", hv::NameHash("b_combat_standoff_initiate") == 0xBDE0FBE381468FD1ull);
    bool swapsFromBarks = true;
    for (const hv::LineSwap& s : hv::kLineSwaps) swapsFromBarks = swapsFromBarks && hv::IsHeroBark(hv::NameHash(s.from));
    Check("voice: every swap is from a bark of the hero's", swapsFromBarks);
    const uint64_t standoff = hv::NameHash("b_combat_standoff_initiate");
    const uint64_t dialogue = hv::NameHash("m_gp_escape_mongols_a-01");
    // No class: silence, every line of the hero's.
    hv::Decision d = hv::Decide(standoff, hv::kHeroSpeaker, 0, hv::Scope::All);
    Check("voice: no class, a bark silent", d.act == hv::Act::Silence && d.speaker == hv::kSilentSpeaker);
    d = hv::Decide(dialogue, hv::kHeroSpeaker, 0, hv::Scope::All);
    Check("voice: no class, dialogue silent", d.act == hv::Act::Silence);
    // A class: its voice, the standoff call as its taunt.
    d = hv::Decide(standoff, hv::kHeroSpeaker, 2, hv::Scope::All);
    Check("voice: Hunter's taunt for the standoff call", d.act == hv::Act::Class && d.speaker == hv::ClassSpeaker(2) &&
                                                             d.line == hv::NameHash("b_combat_taunt") && d.renamed);
    d = hv::Decide(hv::NameHash("b_buddy_pet_horse"), hv::kHeroSpeaker, 1, hv::Scope::All);
    Check("voice: a line the class has by the same name", d.act == hv::Act::Class && !d.renamed &&
                                                              d.line == hv::NameHash("b_buddy_pet_horse"));
    d = hv::Decide(dialogue, hv::kHeroSpeaker, 3, hv::Scope::All);
    Check("voice: dialogue in the class's voice (silent where it has none)", d.act == hv::Act::Class &&
                                                                                 d.line == dialogue);
    // `voice barks`: the dialogue stays the game's.
    d = hv::Decide(dialogue, hv::kHeroSpeaker, 0, hv::Scope::Barks);
    Check("voice: barks only leaves dialogue", d.act == hv::Act::Keep && d.speaker == hv::kHeroSpeaker);
    d = hv::Decide(standoff, hv::kHeroSpeaker, 0, hv::Scope::Barks);
    Check("voice: barks only takes a bark", d.act == hv::Act::Silence);
    // `voice off`, and other speakers: never touched.
    d = hv::Decide(standoff, hv::kHeroSpeaker, 2, hv::Scope::Off);
    Check("voice: off keeps the hero", d.act == hv::Act::Keep && d.line == standoff && d.speaker == hv::kHeroSpeaker);
    d = hv::Decide(standoff, hv::NameHash("yuna"), 1, hv::Scope::All);
    Check("voice: another speaker untouched", d.act == hv::Act::Keep && d.speaker == hv::NameHash("yuna"));
    Check("voice: names known", std::string(hv::LineName(standoff)) == "b_combat_standoff_initiate" &&
                                    std::string(hv::LineName(hv::NameHash("b_combat_taunt"))) == "b_combat_taunt" &&
                                    hv::LineName(dialogue) == nullptr);
    hv::Tally t;
    Check("voice: an empty tally is quiet", !t.Any());
    t.asked = 3;
    t.classPlayed = 1;
    t.classNone = 2;
    Check("voice: the tally line", hv::TallyLine(t, 60).find("in 60 s 3 line(s)") == 0);
    // The resolver's one-speaker fallback (live 2026-12-18: `b_exert_combat_dying~hero+02` played in a class voice).
    Check("voice: the hero's files by their speaker",
          hv::IsHeroFile("b_exert_combat_dying~hero+02") && hv::IsHeroFile("b_exert_combat_kill~hero+12") &&
              hv::IsHeroFile("b_exert_combat_dash~hero") && hv::IsHeroFile("b_exert_bite_damage~hero.wem") &&
              hv::IsHeroFile("b_exert_land_hard_injured~hero+10.wem"));
    Check("voice: not the hero's files", !hv::IsHeroFile("b_combat_taunt~yuna+07") &&
                                             !hv::IsHeroFile("b_exert_breathe~shimura+03") &&
                                             !hv::IsHeroFile("b_exert_combat_kill~heroine+01") &&
                                             !hv::IsHeroFile("b_exert_combat_kill~her+01") &&
                                             !hv::IsHeroFile("b_hero_assassinates_npc") && !hv::IsHeroFile("") &&
                                             !hv::IsHeroFile(nullptr) && !hv::IsHeroFile("x~"));
    Check("voice: a taken line that found the hero's file is asked again (class voice or silence)",
          hv::MustSilence(hv::Act::Class, true, true) && hv::MustSilence(hv::Act::Silence, true, true));
    Check("voice: never otherwise", !hv::MustSilence(hv::Act::Keep, true, true) &&
                                        !hv::MustSilence(hv::Act::Class, true, false) &&
                                        !hv::MustSilence(hv::Act::Class, false, true) &&
                                        !hv::MustSilence(hv::Act::Silence, false, false));
    Check("voice: the line no file has", hv::kNoLine != hv::kSilentSpeaker && hv::kNoLine != ~0ull &&
                                             !hv::IsHeroBark(hv::kNoLine) && hv::LineName(hv::kNoLine) == nullptr);
    // Every line the live logs caught in the hero's own voice is taken (Decide) and its file is the hero's:
    // the hook asks it again, so the "played anyway" count stays 0.
    bool allCaught = true;
    for (const char* f : {"b_exert_combat_dying~hero+02", "b_exert_combat_kill~hero+11", "b_exert_combat_dash~hero+05",
                          "b_exert_bite_damage~hero+01", "b_exert_land_hard_injured~hero+04",
                          "b_exert_land_soft_injured~hero+05", "b_exert_combat_kick_injured~hero+07",
                          "b_exert_combat_swing_double~hero+04", "b_exert_assassination_struggle_quiet~hero+06"}) {
        std::string lineName(f);
        lineName.resize(lineName.find('~'));
        for (int option = 0; option < hv::kClassCount; ++option) {
            const hv::Decision d = hv::Decide(hv::NameHash(lineName.c_str()), hv::kHeroSpeaker, option, hv::Scope::All);
            allCaught = allCaught && d.act != hv::Act::Keep && hv::MustSilence(d.act, true, hv::IsHeroFile(f));
        }
    }
    Check("voice: the 9 exert lines seen live are all caught, in every class and in none", allCaught);
    hv::Tally caughtT;
    caughtT.asked = 2;
    caughtT.silenced = 2;
    caughtT.heroCaught = 2;
    Check("voice: the tally names the caught ones", hv::TallyLine(caughtT, 60).find(
                                                         "0 of the hero's own that played anyway, 2 of the hero's own "
                                                         "caught and silenced") != std::string::npos);
    // creator.txt `voice`.
    Check("voice: on by default", Config{}.voice == hv::Scope::All && ParseConfig("", false).voice == hv::Scope::All);
    Check("voice: words", ParseConfig("voice barks\n", true).voice == hv::Scope::Barks &&
                              ParseConfig("voice off\n", true).voice == hv::Scope::Off &&
                              ParseConfig("voice on\n", true).voice == hv::Scope::All &&
                              ParseConfig("voice all\n", true).voice == hv::Scope::All &&
                              ParseConfig("voice loud\n", true).unknown == 1);
    Config c;
    Look l;
    Check("voice: the default look is silent", VoiceOption(l, c) == 0 && VoiceScope(c) == hv::Scope::All);
    l.pick[static_cast<int>(Row::Sounds)] = OptionIndex(Row::Sounds, "ronin");
    Check("voice: the Ronin's", VoiceOption(l, c) == 3);
    Config off = ParseConfig("off\n", true);
    Check("voice: creator off is the game's own", VoiceScope(off) == hv::Scope::Off && VoiceOption(l, off) == 0);
    Config noRow = ParseConfig("sounds off\n", true);
    Check("voice: no row, no class voice (still silent)", VoiceOption(l, noRow) == 0 && VoiceScope(noRow) == hv::Scope::All);
    // The page's words: gender-neutral, no name of the game's hero, within the column.
    bool clean = true;
    for (int i = 0; i < hv::kClassCount; ++i) {
        for (const char* text : {"", "voice barks\n", "voice off\n"}) {
            Look k;
            k.pick[static_cast<int>(Row::Sounds)] = i;
            const Config cc = ParseConfig(text, *text != 0);
            for (const std::string& line : Page(k, cc, PageState{}).lines) {
                clean = clean && line.size() <= 48 && line.find("Jin") == std::string::npos &&
                        line.find(" he ") == std::string::npos && line.find(" his ") == std::string::npos;
            }
        }
    }
    Check("voice: the page's lines fit and never name the game's hero", clean);
    Check("voice: the page says the voice", VoiceLine(l, c) == "Voice: the Ronin's own" &&
                                                VoiceLine(Look{}, c) == "Voice: none, silent");
}

void Config_() {
    Config c = ParseConfig("", false);
    Check("config: no file is on, preview on, sounds on", c.on && c.preview && c.sounds && c.unknown == 0);
    c = ParseConfig("on\n", true);
    Check("config: on", c.on && c.unknown == 0);
    c = ParseConfig("off # all of it\n", true);
    Check("config: off", !c.on && c.unknown == 0);
    c = ParseConfig("on\npreview off\nsounds OFF\npreview_distance 999\npreview_side -200\nwhat\n", true);
    Check("config: words", c.on && !c.preview && !c.sounds && c.distanceCm == kMostDistanceCm &&
                               c.sideDeg == -kMostSideDeg && c.unknown == 1);
    c = ParseConfig("set look hunter hero_archer_armor_rank1 HERO_ARCHER_ARMOR_SHARED\nset helmet hidden x\n"
                    "set look own x\nset look nobody x\n",
                    true);
    // "hunter" is a key of her Look list too (HeroineLooks.h): the line is a set for each body
    // (his MeshesOf reads only his, HerMeshesOf only hers).
    Check("config: a mesh set for a look", c.sets.size() == 2 && c.sets[0].row == Row::Look && c.sets[0].key == "hunter" &&
                                               !c.sets[0].her && c.sets[1].her && c.unknown == 3);
    Check("config: the set's meshes, lower case",
          MeshesOf(Row::Look, OptionIndex(Row::Look, "hunter"), c) == "hero_archer_armor_rank1 hero_archer_armor_shared");
    Check("config: the other looks keep theirs", MeshesOf(Row::Look, 1, c) == kLooks[1].meshes);
}

void Plans() {
    const Config c;
    Check("plan: the game's own look touches nothing", Plan(Look{}, c).empty());
    Look l;
    l.pick[static_cast<int>(Row::Hair)] = OptionIndex(Row::Hair, "sakai");
    std::vector<GroupWant> p = Plan(l, c);
    const GroupWant* sakai = Find(p, "hero_hair_sakai_rank1");
    const GroupWant* ronin = Find(p, "hero_hair_ronin");
    Check("plan: the hair chosen is shown", sakai && sakai->want == Want::Show);
    Check("plan: the other hairs hidden", ronin && ronin->want == Want::Hide && Find(p, "hero_mask_kitsune_hair"));
    Check("plan: the beard is not the hair's", !Find(p, "hero_hair_beard"));
    Check("plan: the hash is the group's", sakai && sakai->hash == tsv::appearance::NameHash("hero_hair_sakai_rank1_grp"));
    bool once = true;
    for (size_t i = 0; i < p.size(); ++i) {
        for (size_t j = i + 1; j < p.size(); ++j) once = once && p[i].hash != p[j].hash;
    }
    Check("plan: each group once", once);

    l = Look{};
    l.pick[static_cast<int>(Row::Look)] = OptionIndex(Row::Look, "samurai_ash");
    p = Plan(l, c);
    const GroupWant* ash = Find(p, "hero_samurai_armor_legends_ash");
    const GroupWant* boots = Find(p, "hero_samurai_armor_footwear_all_ranks");
    const GroupWant* sakaiArmour = Find(p, "hero_sakai_armor_rank3");
    Check("plan: the class look shown over the outfit hidden", ash && ash->want == Want::Show && boots &&
                                                                  boots->want == Want::Show);
    Check("plan: the other outfits hidden", sakaiArmour && sakaiArmour->want == Want::Hide);
    Check("plan: the body never touched", !Find(p, "hero_body_torso") && !Find(p, "hero_head"));
    Check("plan: the head pieces not the look's", !Find(p, "hero_sakai_armor_rank3_helmet"));

    // The Samurai, Ash on its armour (the Legends pieces are add-ons: bout of 12-18, 10 parts).
    Check("plan: the Ash on the Samurai armour's rank 3", Find(p, "hero_samurai_armor_base_rank_1_2_3") &&
                                                              Find(p, "hero_samurai_armor_base_rank_1_2_3")->want == Want::Show &&
                                                              Find(p, "hero_samurai_armor_elite_rank_3")->want == Want::Show);

    l = Look{};
    l.pick[static_cast<int>(Row::Helmet)] = 1;
    l.pick[static_cast<int>(Row::Beard)] = kBeardOff;
    l.pick[static_cast<int>(Row::Mask)] = OptionIndex(Row::Mask, "wolf");
    p = Plan(l, c);
    const GroupWant* helmet = Find(p, "hero_sakai_armor_rank3_helmet");
    const GroupWant* hat = Find(p, "hero_samurai_ronin_straw_hat1");
    const GroupWant* wolf = Find(p, "hero_mask_half_wolf");
    const GroupWant* kitsune = Find(p, "hero_mask_kitsune");
    const GroupWant* beard = Find(p, "hero_hair_beard");
    Check("plan: helmet hidden hides helmets and hats", helmet && helmet->want == Want::Hide && hat &&
                                                            hat->want == Want::Hide);
    Check("plan: the mask chosen shown, the others hidden", wolf && wolf->want == Want::Show && kitsune &&
                                                                kitsune->want == Want::Hide);
    Check("plan: beard Off hides it", beard && beard->want == Want::Hide);
    Check("plan: no hair row, no hair touched", !Find(p, "hero_hair_ronin"));

    // A helmet chosen: its pieces shown (with the crest), every other head piece hidden.
    l = Look{};
    l.pick[static_cast<int>(Row::Helmet)] = OptionIndex(Row::Helmet, "sakai_3");
    p = Plan(l, c);
    const GroupWant* antlers = Find(p, "hero_sakai_armor_rank3_helmet_antlers");
    const GroupWant* straw = Find(p, "hero_samurai_ronin_straw_hat1");
    Check("plan: the helmet chosen shown with its crest", Find(p, "hero_sakai_armor_rank3_helmet")->want == Want::Show &&
                                                              antlers && antlers->want == Want::Show);
    Check("plan: the other head pieces hidden", straw && straw->want == Want::Hide &&
                                                    Find(p, "hero_sakai_armor_rank3_helmet_legend_crest")->want == Want::Hide);
    Check("plan: a helmet touches no mask, hair or outfit", !Find(p, "hero_mask_kitsune") && !Find(p, "hero_hair_ronin") &&
                                                                !Find(p, "hero_sakai_armor_rank3"));

    // The beard On is the game's own: nothing.
    l = Look{};
    Check("plan: beard On (the game's) touches nothing", Plan(l, c).empty());
    // A beard mask: shown, the beard under it and every other mask hidden.
    l.pick[static_cast<int>(Row::Beard)] = OptionIndex(Row::Beard, "menpo");
    p = Plan(l, c);
    const GroupWant* menpo = Find(p, "hero_mask_half_menpo_beard");
    beard = Find(p, "hero_hair_beard");
    kitsune = Find(p, "hero_mask_kitsune");
    Check("plan: the beard mask shown", menpo && menpo->want == Want::Show && menpo->row == Row::Beard);
    Check("plan: the beard under it and the other masks hidden", beard && beard->want == Want::Hide && kitsune &&
                                                                     kitsune->want == Want::Hide &&
                                                                     Find(p, "hero_mask_half_big_mustache")->want == Want::Hide);
    // With a mask chosen in the Mask row, that mask wins: the beard mask is not shown.
    l.pick[static_cast<int>(Row::Mask)] = OptionIndex(Row::Mask, "kitsune");
    p = Plan(l, c);
    menpo = Find(p, "hero_mask_half_menpo_beard");
    kitsune = Find(p, "hero_mask_kitsune");
    beard = Find(p, "hero_hair_beard");
    Check("plan: a Mask row mask wins over the beard mask", kitsune && kitsune->want == Want::Show && menpo &&
                                                                menpo->want == Want::Hide && !beard);
    // With the Mask row on none, the beard mask is the one mask.
    l.pick[static_cast<int>(Row::Mask)] = OptionIndex(Row::Mask, "none");
    p = Plan(l, c);
    menpo = Find(p, "hero_mask_half_menpo_beard");
    Check("plan: no mask but the beard's", menpo && menpo->want == Want::Show);

    // The bare-skinned look: the body's groups shown (the worn armour had them removed).
    l = Look{};
    l.pick[static_cast<int>(Row::Look)] = OptionIndex(Row::Look, "fundoshi");
    p = Plan(l, c);
    const GroupWant* torso = Find(p, "hero_body_torso");
    Check("plan: the fundoshi shows the body", torso && torso->want == Want::Show &&
                                                   Find(p, "hero_underwear")->want == Want::Show &&
                                                   Find(p, "hero_mongol_armor_chest")->want == Want::Hide);

    l = Look{};
    l.pick[static_cast<int>(Row::Mask)] = OptionIndex(Row::Mask, "none");
    p = Plan(l, c);
    bool allHidden = !p.empty();
    for (const GroupWant& g : p) allHidden = allHidden && g.want == Want::Hide;
    Check("plan: no mask hides every mask", allHidden && Find(p, "oni_mask_05"));

    Config off;
    off.on = false;
    l.pick[static_cast<int>(Row::Hair)] = 3;
    Check("plan: creator.txt off touches nothing", Plan(l, off).empty());
}

void SoundValues() {
    Config c = ParseConfig("sounds test\n", true);
    Check("sound: `sounds test` makes the row live", c.sounds && c.soundsTest && c.unknown == 0);
    Look l;
    Check("sound: the game's own", SoundValue(l, c) == 0 && ArchetypeValue(l, c) == -1);
    l.pick[static_cast<int>(Row::Sounds)] = OptionIndex(Row::Sounds, "hunter");
    Check("sound: the Hunter is archer", SoundValue(l, c) == tsv::gamesound::WwiseId("archer"));
    Check("sound: the Hunter's archetype is 1", ArchetypeValue(l, c) == 1);
    l.pick[static_cast<int>(Row::Sounds)] = OptionIndex(Row::Sounds, "assassin");
    Check("sound: the Assassin is ninja", SoundValue(l, c) == tsv::gamesound::WwiseId("ninja"));
    Check("sound: the Assassin's archetype is 3", ArchetypeValue(l, c) == 3);
    Check("sound: hero_legends_archetype's id", tsv::gamesound::WwiseId("hero_legends_archetype") == kLegendsArchetype);
    // The default (bout 354, nothing heard): the row greyed, nothing forced whatever the save says.
    const Config d;
    Check("sound: by default nothing is forced", d.sounds && !d.soundsTest && SoundValue(l, d) == 0 &&
                                                     ArchetypeValue(l, d) == -1);
    Check("sound: `sounds on` is the live row, no outfit test", !ParseConfig("sounds on\n", true).soundsTest &&
                                                                    ParseConfig("sounds on\n", true).sounds);
    c.sounds = false;
    Check("sound: sounds off", SoundValue(l, c) == 0);
}

// The Body row (the owner, 2026-12-18: "It should be a setting in the samurai menu though toggling it
// in the head option for female ..."): Man / Woman, the next model pick's, kept with the look.
void BodyRows() {
    Look l;
    PageState s;
    s.headView = true;
    Check("body row: Man by default", BodyRowLabel(l, false) == "Body: Man" && !WantsHer(l, false));
    Check("body row: creator.txt `body heroine` when nothing chosen", WantsHer(l, true) &&
                                                                         BodyRowLabel(l, true) == "Body: Woman");
    std::string status;
    Check("body row: a click chooses the Woman", BodyClick(kBodyRow, &l, false, &status) && l.want == "heroine" &&
                                                      status == "Body: Woman" && WantsHer(l, false));
    Check("body row: the choice wins over creator.txt", WantsHer(l, false) && WantsHer(l, true));
    Check("body row: not another row", !BodyClick("next:hair", &l, false, &status) && l.want == "heroine");
    Check("body row: the options stay the worn body's until the game gives hers", l.body == "hero");
    bool wait = false;
    for (const std::string& line : Page(l, Config{}, s).lines) wait = wait || line == BodyWaitLine(true, true);
    Check("body row: the page says it comes when the menu closes (body_live, on by default)",
          wait && BodyWaitLine(true, true).find("when the menu closes") != std::string::npos);
    Config notLive;
    notLive.bodyLive = false;
    wait = false;
    for (const std::string& line : Page(l, notLive, s).lines) wait = wait || line == BodyWaitLine(true);
    Check("body row: with `body_live off` the page says it comes with the next load",
          wait && BodyWaitLine(true).find("next load") != std::string::npos);
    s.heroine = true;
    wait = false;
    for (const std::string& line : Page(l, Config{}, s).lines) wait = wait || line.find("next load") != std::string::npos;
    Check("body row: no wait line once she is worn", !wait);
    s.heroine = false;
    l.pick[static_cast<int>(Row::Hair)] = 1;
    Check("body row: Reset keeps the body chosen", Click(kResetRow, &l, &status) && l.Game() && l.want == "heroine");
    Check("body row: a click back to the Man", BodyClick(kBodyRow, &l, true, &status) && l.want == "hero" &&
                                                 !WantsHer(l, true) && status == "Body: Man");
    Check("body row: a choice changes the look (saved)", l != Look{});
    // Saved with the look, per slot.
    Saved saved;
    saved.current.want = "heroine";
    SlotWritten(&saved, "manual_0001.sav");
    saved.current.want = "hero";
    SlotWritten(&saved, "auto.sav");
    Saved back;
    std::string error;
    Check("body row: the file read back", FromJson(ToJson(saved), &back, &error) && back.slots.size() == 2);
    Check("body row: each slot keeps its body", back.slots.size() == 2 && back.slots[0].look.want == "heroine" &&
                                                    back.slots[1].look.want == "hero" && back.current.want == "hero");
    Check("body row: loading a slot brings its body back", SlotRead(&back, "manual_0001.sav") &&
                                                               back.current.want == "heroine");
    Check("body row: \"want\" written only when chosen", ToJson(Saved{}).find("want") == std::string::npos &&
                                                             ToJson(saved).find("\"want\": \"heroine\"") != std::string::npos);
    Saved old;
    Check("body row: an old file (no want) reads as none chosen",
          FromJson("{ \"version\": 1, \"current\": { \"body\": \"hero\", \"hair\": \"game\" }, \"slots\": {} }", &old,
                   &error) &&
              old.current.want.empty());
    Saved odd;
    Check("body row: an unknown want is none",
          FromJson("{ \"version\": 1, \"current\": { \"want\": \"ghost\" }, \"slots\": {} }", &odd, &error) &&
              odd.current.want.empty());
    // A body change of the worn model keeps the choice.
    Look moved = l;
    moved.want = "heroine";
    Check("body row: the worn body moving keeps the choice", tsv::heroine::ChangeBody(&moved, tsv::heroine::Body::Heroine) &&
                                                               moved.want == "heroine" && moved.body == "heroine");
}

// The Head view (the owner, 2026-12-18: "I just looked at samurai and expected a head menu"), the
// Band row, the heroine's rows, the old saves' bands, `body heroine`.
void HeadViews() {
    Look l;
    PageState s;
    s.headView = true;
    s.headHidden = true;
    const im::PageContent h = Page(l, Config{}, s);
    Check("head: the hero's Body, Hair, Beard, Band and Back",
          h.rows.size() == 5 && h.rows[0].id == kBodyRow && h.rows[0].label == "Body: Man" &&
              h.rows[1].id == "next:hair" && h.rows[2].id == "next:beard" && h.rows[3].id == "next:band" &&
              h.rows[4].id == kFirstView && h.rows[4].label == "Back");
    bool fits = h.lines.size() <= static_cast<size_t>(im::kMaxLines) && h.rows.size() <= static_cast<size_t>(im::kSideRows);
    for (const std::string& line : h.lines) fits = fits && line.size() <= 48;
    bool words = true;
    for (const im::PageRow& r : h.rows) words = words && im::OneWord(r.label);
    Check("head: fits, one word a row", fits && words);
    bool help = false;
    for (const std::string& line : h.lines) help = help || line == kBeardHelp;
    Check("head: where to see it with the head hidden", help);
    s.heroine = true;
    Look herBody;
    herBody.body = "heroine";
    const im::PageContent her = Page(herBody, Config{}, s);
    // On her body (2026-12-18, the heroine wiring) the Hair and Beard rows read her lists: Hair,
    // Brows (the Beard row's place); her bands are Helmet options (no Band row).
    Check("head: on the heroine's body Body, her Hair, Brows and Back",
          her.rows.size() == 4 && her.rows[0].id == kBodyRow && her.rows[1].id == "next:hair" &&
              her.rows[1].label == "Hair: game's" && her.rows[2].id == "next:beard" &&
              her.rows[2].label == "Brows: game's" && her.rows[3].id == kFirstView);
    std::string all;
    for (const std::string& line : her.lines) all += line + " ";
    for (const char* bad : {" he ", " him ", " his ", "Jin", " she ", " her ", "She ", "Her "}) {
        Check("head: gender-neutral words", all.find(bad) == std::string::npos);
    }
    Config wants = ParseConfig("body heroine\nbody_live off\n", true);
    s.heroine = false;
    bool next = false;
    for (const std::string& line : Page(l, wants, s).lines) next = next || line.find("next load") != std::string::npos;
    Check("head: `body heroine` before her model is worn: from the next load", next);
    BodyRows();
    bool head = false;
    Check("view: the Head row opens it", ViewClick(kHeadView, &head) && head);
    Check("view: Back leaves it", ViewClick(kFirstView, &head) && !head);
    Check("view: a choice's row is not a view's", !ViewClick("next:hair", &head) && !head);
    std::string status;
    Check("view: a band", Click("next:band", &l, &status) && l.at(Row::Band) == 1 && status == "Band: none");
    Check("view: a brow", Click("next:brow", &l, &status) && status == "Brow: 1");

    // creator.txt `body`.
    Check("body: hero by default", !Config{}.heroine && !ParseConfig("", false).heroine &&
                                       !ParseConfig("body hero\n", true).heroine);
    Check("body: heroine", wants.heroine && wants.unknown == 0);
    Check("body: another word not understood", ParseConfig("body ghost\n", true).unknown == 1);

    // The plan: a band over a hidden helmet, and "none".
    Look b;
    b.pick[static_cast<int>(Row::Helmet)] = OptionIndex(Row::Helmet, "hidden");
    b.pick[static_cast<int>(Row::Band)] = OptionIndex(Row::Band, "band_3");
    std::vector<GroupWant> plan = Plan(b, Config{});
    const GroupWant* band = Find(plan, "hero_headband_reward_03");
    const GroupWant* other = Find(plan, "hero_headband_rope");
    const GroupWant* hat = Find(plan, "hero_samurai_ronin_straw_hat1");
    Check("plan: the band shown over the hidden helmet", band && band->want == Want::Show && band->row == Row::Band);
    Check("plan: the other bands and the hats hidden", other && other->want == Want::Hide && hat && hat->want == Want::Hide);
    b.pick[static_cast<int>(Row::Helmet)] = OptionIndex(Row::Helmet, "straw_1");
    plan = Plan(b, Config{});
    band = Find(plan, "hero_headband_reward_03");
    hat = Find(plan, "hero_samurai_ronin_straw_hat1");
    Check("plan: a band with a hat", band && band->want == Want::Show && hat && hat->want == Want::Show);
    b.pick[static_cast<int>(Row::Band)] = OptionIndex(Row::Band, "none");
    plan = Plan(b, Config{});
    bool noBand = true;
    for (const GroupWant& g : plan) {
        if (g.mesh.find("headband") != std::string::npos) noBand = noBand && g.want == Want::Hide;
    }
    Check("plan: band none hides every band", noBand && Find(plan, "hero_iki_headband_02"));
    Look herLook;
    herLook.pick[static_cast<int>(Row::HerHair)] = OptionIndex(Row::HerHair, "tomoe");
    herLook.pick[static_cast<int>(Row::Brow)] = OptionIndex(Row::Brow, "brow_4");
    plan = Plan(herLook, Config{});
    const GroupWant* tomoe = Find(plan, "jpf_hair_tomoe");
    const GroupWant* hair1 = Find(plan, "jpf_01_hair");
    const GroupWant* brow = Find(plan, "jpf_eyebrow_linchristine");
    const GroupWant* brow1 = Find(plan, "jpf_eyebrow_chenlynn");
    Check("plan: her hair and brow shown, her others hidden", tomoe && tomoe->want == Want::Show && hair1 &&
                                                                  hair1->want == Want::Hide && brow &&
                                                                  brow->want == Want::Show && brow1 &&
                                                                  brow1->want == Want::Hide);
    Check("plan: her face never touched", !Find(plan, kHeroineFace) && PartOf(kHeroineFace) == Part::Body);
    Check("plan: her rows leave his groups", !Find(plan, "hero_hair_ronin") && !Find(plan, "hero_hair_beard"));
    Check("head hide: her face and brows the face's, her hairs the hair's",
          HeadHideOf(kHeroineFace) == HideAs::Face && HeadHideOf("jpf_eyebrow_misawayoko") == HideAs::Face &&
              HeadHideOf("jpf_01_hair_03") == HideAs::Hair && HeadHideOf("samurai_guardian_kaede_hair") == HideAs::Hair);

    // An old save's band in the Helmet row: the Band row's now, the helmet hidden.
    Saved back;
    std::string error;
    int skipped = -1;
    Check("save: an old helmet band moves to the Band row",
          FromJson("{ \"version\": 1, \"current\": { \"helmet\": \"rope_band\", \"hair\": \"ronin\" } }", &back,
                   &error, &skipped) &&
              skipped == 0 && back.current.at(Row::Band) == OptionIndex(Row::Band, "rope_band") &&
              back.current.at(Row::Helmet) == OptionIndex(Row::Helmet, "hidden") &&
              back.current.at(Row::Hair) == OptionIndex(Row::Hair, "ronin"));
    Check("save: a band of its own wins",
          FromJson("{ \"version\": 1, \"current\": { \"helmet\": \"band_1\", \"band\": \"none\" } }", &back,
                   &error, &skipped) &&
              back.current.at(Row::Band) == 1 && back.current.at(Row::Helmet) == 1);
    Saved t;
    t.current.pick[static_cast<int>(Row::Band)] = OptionIndex(Row::Band, "iki_band_2");
    t.current.pick[static_cast<int>(Row::Brow)] = 3;
    t.current.pick[static_cast<int>(Row::HerHair)] = 10;
    Check("save: the head's rows read back", FromJson(ToJson(t), &back, &error, &skipped) && skipped == 0 &&
                                                 back.current == t.current);
    Check("adachi: by its groups' names",
          std::string(kLooks[OptionIndex(Row::Look, "adachi")].meshes).find("hero_adachi") == std::string::npos &&
              std::string(kLooks[OptionIndex(Row::Look, "adachi")].meshes).find("adachi_costume_chest") != std::string::npos);
}

// The heroine wiring (docs/FEMALE-SAMURAI.md 7.4): the rows read the lists of the look's body, the
// plan is hers on her body, creator.txt reads her `set` keys and `masako_probe`, the save keeps her
// keys with her body; the hero's body exactly as before.
void HeroineWiring() {
    namespace hn = tsv::heroine;
    bool his = true;
    for (int r = 0; r < kRows; ++r) {
        const Options a = OptionsOf(static_cast<Row>(r)), b = OptionsForBody("hero", static_cast<Row>(r));
        his = his && a.list == b.list && a.count == b.count;
    }
    Check("wire: the hero's body reads his lists, every row", his);
    Check("wire: her lists (Hair 10, Brows 6, Look 8, Mask 25, Helmet 13, Sounds; no Band)",
          OptionsForBody("heroine", Row::Hair).count == 11 && OptionsForBody("heroine", Row::Beard).count == 7 &&
              OptionsForBody("heroine", Row::Look).count == 9 && OptionsForBody("heroine", Row::Mask).count == 27 &&
              OptionsForBody("heroine", Row::Helmet).count == 15 && OptionsForBody("heroine", Row::Sounds).count == 5 &&
              OptionsForBody("heroine", Row::Band).count == 0 && OptionsForBody("heroine", Row::Brow).count == 0 &&
              OptionsForBody("heroine", Row::HerHair).count == 0);
    Look l;
    l.body = "heroine";
    std::string status;
    Check("wire: her Brows clicked", Click("next:beard", &l, &status) && status == "Brows: Brows 1");
    Check("wire: no Band row on her", !Click("next:band", &l, &status) && l.at(Row::Band) == 0);
    Click("next:hair", &l, &status);
    Click("next:hair", &l, &status);
    Check("wire: her Hair 3", Click("next:hair", &l, &status) && status == "Hair: Hair 3");
    Missing skip;
    skip.bits[static_cast<int>(Row::Hair)] = 1ull << 4;  // Hair 4 not on the model
    Check("wire: an option of hers not on the model skipped", Click("next:hair", &l, &status, &skip) &&
                                                                  status == "Hair: Hair 5");
    l.pick[static_cast<int>(Row::Hair)] = 3;
    const std::string d = Describe(l);
    std::printf("%s\n", d.c_str());
    Check("wire: the log names her rows", d.find("hair hair_3") != std::string::npos &&
                                              d.find("brows brows_1") != std::string::npos &&
                                              d.find("band") == std::string::npos && d.find("(body heroine)") != std::string::npos);
    {
        const im::PageContent p = Page(l, Config{}, PageState{});
        bool words = true;
        for (const im::PageRow& r : p.rows) words = words && im::OneWord(r.label);
        Check("wire: her first view Head, Look, Mask, Helmet, Sounds, Reset; one word a row",
              p.rows.size() == 6 && p.rows[1].label == "Look: game's" && p.rows[2].label == "Mask: game's" && words);
        bool hair = false;
        for (const std::string& line : p.lines) hair = hair || line == "Hair: Hair 3";
        Check("wire: her hair on the first view's lines", hair);
        PageState hs;
        hs.headView = true;
        hs.heroine = true;
        hs.headHidden = true;
        const im::PageContent h = Page(l, Config{}, hs);
        bool bands = false, help = false;
        for (const std::string& line : h.lines) {
            bands = bands || line == "Bands and hats: the Helmet row.";
            help = help || line == kBrowsHelp;
        }
        Check("wire: her Head view says where the bands are, how to see the brows", bands && help);
    }
    // The plan: hers on her body; his own groups never.
    const std::vector<GroupWant> plan = Plan(l, Config{});
    bool hisGroup = false;
    for (const GroupWant& g : plan) hisGroup = hisGroup || g.mesh.rfind("hero_hair", 0) == 0;
    Check("wire: her plan on her body", Find(plan, "jpf_01_hair_03") && Find(plan, "jpf_01_hair_03")->want == Want::Show &&
                                            Find(plan, "jpf_eyebrow_chenlynn") && !hisGroup);
    Check("wire: the plan is HerPlan's", plan.size() == hn::HerPlan(l, Config{}).size());
    Look herGame;
    herGame.body = "heroine";
    Check("wire: her game's own look touches nothing", Plan(herGame, Config{}).empty());

    // creator.txt.
    const Config hash = ParseConfig("set look hunter reiko_raid #EDE61A457479B209\n", true);
    // His parser takes `#` as a comment (as before: his set is the words before it); hers keeps the
    // hash word.
    Check("wire: her set keeps a hash word", hash.unknown == 0 && hash.sets.size() == 2 && !hash.sets[0].her &&
                                                 hash.sets[0].meshes == "reiko_raid" && hash.sets[1].her &&
                                                 hash.sets[1].meshes == "reiko_raid #ede61a457479b209");
    Check("wire: her hunter look reads her set",
          hn::HerMeshesOf(Row::Look, hn::HerOptionIndex(Row::Look, "hunter"), hash) == "reiko_raid #ede61a457479b209");
    const Config both = ParseConfig("set look hunter hero_archer_armor_rank1\n", true);
    Check("wire: a key of both lists: a set for each body", both.unknown == 0 && both.sets.size() == 2 &&
                                                                !both.sets[0].her && both.sets[1].her);
    const Config hairSet = ParseConfig("set hair hair_3 jpf_02_hair\n", true);
    Check("wire: her hair key understood (his parser refused it)", hairSet.unknown == 0 && hairSet.sets.size() == 1 &&
                                                                       hairSet.sets[0].row == Row::Hair);
    const Config probe = ParseConfig("on\nmasako_probe\n", true);
    Check("wire: masako_probe read", probe.masakoProbe && probe.unknown == 0 && hn::ProbeAsked("on\nmasako_probe\n") &&
                                         !ParseConfig("on\n", true).masakoProbe);

    // The save: her keys with her body, read back by her lists.
    Saved sv;
    sv.current = l;
    sv.current.pick[static_cast<int>(Row::Look)] = hn::HerOptionIndex(Row::Look, "samurai");
    sv.current.pick[static_cast<int>(Row::Mask)] = hn::HerOptionIndex(Row::Mask, "oni_3");
    sv.current.pick[static_cast<int>(Row::Helmet)] = hn::HerOptionIndex(Row::Helmet, "band_2");
    sv.current.pick[static_cast<int>(Row::Sounds)] = 2;
    const std::string json = ToJson(sv);
    Saved back;
    std::string error;
    int skipped = -1;
    Check("wire: her look saved with her keys", json.find("\"body\": \"heroine\"") != std::string::npos &&
                                                    json.find("\"beard\": \"brows_1\"") != std::string::npos &&
                                                    json.find("\"hair\": \"hair_3\"") != std::string::npos &&
                                                    json.find("\"helmet\": \"band_2\"") != std::string::npos);
    Check("wire: her look read back", FromJson(json, &back, &error, &skipped) && skipped == 0 && back.current == sv.current);
    Check("wire: his keys on her body are not hers",
          FromJson("{ \"version\": 1, \"current\": { \"body\": \"heroine\", \"hair\": \"ronin\" } }", &back, &error,
                   &skipped) &&
              skipped == 1 && back.current.at(Row::Hair) == 0 && back.current.body == "heroine");
    // v0.4.0's Ronin look on the woman's body (a hat alone, gone now): the Kannagi's becomes its Guardian,
    // once (it is saved as that), in the slots too; every other class keeps the armour worn.
    const std::string her = "{ \"body\": \"heroine\", \"class\": \"kannagi\", \"look\": \"ronin\" }";
    Check("wire: the Kannagi's old Ronin look on her is the Guardian",
          FromJson("{ \"version\": 1, \"current\": " + her + ", \"slots\": { \"auto.sav\": " + her + " } }", &back, &error, &skipped) &&
              skipped == 0 && back.current.at(Row::Look) == hn::HerOptionIndex(Row::Look, "guardian") &&
              back.current.at(Row::Look) > 0 && back.slots.size() == 1 && back.slots[0].look == back.current &&
              ToJson(back).find("\"look\": \"guardian\"") != std::string::npos && ToJson(back).find("ronin") == std::string::npos);
    for (const char* cls : {"", "yaiba", "raika", "kagero"}) {
        Check((std::string("wire: the old Ronin look on her, class \"") + cls + "\": the armour worn").c_str(),
              FromJson(std::string("{ \"version\": 1, \"current\": { \"body\": \"heroine\", \"class\": \"") + cls +
                           "\", \"look\": \"ronin\" } }",
                       &back, &error, &skipped) &&
                  back.current.at(Row::Look) == 0);
    }
    Check("wire: his Ronin look stays the Ronin's",
          FromJson("{ \"version\": 1, \"current\": { \"body\": \"hero\", \"class\": \"kannagi\", \"look\": \"ronin\" } }", &back, &error,
                   &skipped) &&
              skipped == 0 && back.current.at(Row::Look) == OptionIndex(Row::Look, "ronin"));
    Check("wire: an old save with no body is the hero's",
          FromJson("{ \"version\": 1, \"current\": { \"hair\": \"ronin\" } }", &back, &error, &skipped) &&
              back.current.body == "hero" && back.current.at(Row::Hair) == OptionIndex(Row::Hair, "ronin"));
}

void Pages() {
    Look l;
    const im::PageContent p = Page(l, Config{}, PageState{});
    Check("page: its title", p.title == kPageName);
    Check("page: the side column", p.side && p.dots.empty());
    Check("page: Head, Look, Mask, Helmet, Sounds and the reset", p.rows.size() == 6 && p.rows[0].id == kHeadView &&
                                                                     p.rows[0].label == "Head" &&
                                                                     p.rows[1].id == "next:look" &&
                                                                     p.rows[4].id == "next:sounds");
    Check("page: within the side column's rows", p.rows.size() <= static_cast<size_t>(im::kSideRows));
    Check("page: within the lines", p.lines.size() <= static_cast<size_t>(im::kMaxLines));
    Check("page: the reset greyed with the game's look", !p.rows.back().enabled);
    Config noSounds;
    noSounds.sounds = false;
    Check("page: no sounds row with sounds off", Page(l, noSounds, PageState{}).rows.size() == 5);
    {
        const im::PageRow& sounds = p.rows[4];
        Check("page: the sounds row live, none by default", sounds.id == "next:sounds" && sounds.enabled &&
                                                                sounds.label == "Sounds: none" &&
                                                                im::OneWord(sounds.label));
        const im::PageContent live = Page(l, ParseConfig("sounds test\n", true), PageState{});
        Check("page: `sounds test` the row live", live.rows[4].enabled);
        bool every = true;
        for (const im::PageRow& r : p.rows) every = every && im::OneWord(r.label);
        Check("page: every row one word", every);
    }
    bool fit = true;
    l.pick[static_cast<int>(Row::Sounds)] = 1;
    PageState s;
    s.previewOn = true;
    s.shown = 3;
    s.hidden = 120;
    s.missing = 2;
    s.headHidden = true;
    const im::PageContent q = Page(l, Config{}, s);
    for (const std::string& line : q.lines) fit = fit && line.size() <= 48;
    Check("page: the lines fit left of the rows", fit && q.lines.size() <= static_cast<size_t>(im::kMaxLines));
    bool help = false;
    for (const std::string& line : q.lines) help = help || line == kBeardHelp;
    Check("page: the head hidden in your view: where to see the beard", help);
    bool noHelp = true;
    for (const std::string& line : Page(l, Config{}, PageState{}).lines) noHelp = noHelp && line != kBeardHelp;
    Check("page: no such line when the head is seen", noHelp);
    const im::PageContent t = Page(l, ParseConfig("sounds test\n", true), s);
    Check("page: within the lines with the outfit test too", t.lines.size() <= static_cast<size_t>(im::kMaxLines));
    {
        // The Class row clicked (Classes.h ClassLines): every class's lines in place of the look's, the
        // spirit start's line still fits, the rows the same one word each.
        PageState cs = s;
        cs.classes = true;
        cs.classSettings = tsv::classes::Parse(true, "");
        cs.classFocus = true;
        bool classFit = true, classWords = true, classSame = true;
        for (int i = 0; i < tsv::classes::kClasses; ++i) {
            Look cl = l;
            cl.cls = tsv::classes::IdOf(static_cast<tsv::classes::Class>(i));
            if (cl.cls == "none") cl.cls.clear();
            const im::PageContent cp = Page(cl, Config{}, cs);
            classFit = classFit && cp.lines.size() + 1 <= static_cast<size_t>(im::kMaxLines);
            for (const std::string& line : cp.lines) classFit = classFit && line.size() <= 48;
            for (const im::PageRow& r : cp.rows) classWords = classWords && im::OneWord(r.label);
            PageState plain = cs;
            plain.classFocus = false;
            classSame = classSame && Page(cl, Config{}, plain).rows.size() == cp.rows.size() &&
                        cp.lines.back() == "Click Class for the next path.";
        }
        Check("page: the class's lines fit (with the spirit start's line)", classFit);
        Check("page: the class's lines keep one word a row", classWords && classSame);
    }
    HeadViews();
    // The page fits the menu: seven pages at most, the creator one of them.
    Check("page: the menu has room (kMaxPages)", im::kMaxPages >= 7);

    std::string status;
    Look k;
    Check("click: next hair", Click("next:hair", &k, &status) && k.at(Row::Hair) == 1 && status == "Hair: Ronin");
    for (int i = 1; i < OptionsOf(Row::Hair).count; ++i) Click("next:hair", &k, nullptr);
    Check("click: round to the game's", k.at(Row::Hair) == 0);
    Click("next:helmet", &k, nullptr);
    Check("click: helmet hidden", k.at(Row::Helmet) == 1);
    Check("click: reset", Click("reset", &k, &status) && k.Game());
    Check("click: reset again does nothing", !Click("reset", &k, &status));
    Check("click: not a row", !Click("next:legs", &k, &status) && !Click("what", &k, &status));

    // Options not on the model are skipped (bout 354: the five Oni masks showed nothing).
    Missing missing;
    for (int i = OptionIndex(Row::Mask, "kitsune"); i <= OptionIndex(Row::Mask, "hashihime"); ++i) {
        missing.bits[static_cast<int>(Row::Mask)] |= 1ull << i;
    }
    Look m;
    m.pick[static_cast<int>(Row::Mask)] = OptionIndex(Row::Mask, "none");
    Check("click: past the missing masks", Click("next:mask", &m, &status, &missing) &&
                                               m.at(Row::Mask) == OptionIndex(Row::Mask, "kiba_fudo"));
    // The beard row's words.
    Look b;
    Check("click: beard Off", Click("next:beard", &b, &status) && status == "Beard: Off");
    Check("click: the beard On is the game's", Look{}.at(Row::Beard) == 0 && RowLabel(Look{}, Row::Beard) == "Beard: On");
    Check("click: the game's own is never missing", !missing.Has(Row::Mask, 0));
    Missing all;
    all.bits[static_cast<int>(Row::Helmet)] = ~0ull;
    Look h;
    Check("click: every other option missing goes round to the game's own", Click("next:helmet", &h, &status, &all) == false &&
                                                                                h.at(Row::Helmet) == 0);
}

void Saves() {
    Saved s;
    s.current.pick[static_cast<int>(Row::Hair)] = OptionIndex(Row::Hair, "kamakura");
    s.current.pick[static_cast<int>(Row::Look)] = OptionIndex(Row::Look, "ronin");
    Check("slots: a save keeps the look", SlotWritten(&s, "manual_0001.sav") && s.slots.size() == 1);
    Check("slots: the same again writes nothing", !SlotWritten(&s, "manual_0001.sav"));
    const Look kept = s.current;
    s.current = Look{};
    Check("slots: auto.sav keeps the game's look", SlotWritten(&s, "auto.sav") && s.slots.size() == 2);
    bool found = false;
    Check("slots: loading a slot brings its look", SlotRead(&s, "manual_0001.sav", &found) && found && s.current == kept);
    Check("slots: one with no record keeps the look", !SlotRead(&s, "manual_0009.sav", &found) && !found &&
                                                          s.current == kept);
    for (int i = 0; i < 80; ++i) SlotWritten(&s, "slot" + std::to_string(i));
    Check("slots: the oldest go", s.slots.size() == kMostSlots && s.slots.front().slot == "slot16");

    Saved t;
    t.current = kept;
    t.current.pick[static_cast<int>(Row::Sounds)] = 2;
    SlotWritten(&t, "manual_0001.sav");
    t.current = Look{};
    const std::string text = ToJson(t);
    Saved back;
    std::string error;
    int skipped = -1;
    Check("json: read back", FromJson(text, &back, &error, &skipped) && skipped == 0);
    Check("json: the look and its slot", back.current == t.current && back.slots.size() == 1 &&
                                             back.slots[0].slot == "manual_0001.sav" && back.slots[0].look == t.slots[0].look);
    Check("json: the body kept for later", text.find("\"body\": \"hero\"") != std::string::npos);
    Check("json: broken", !FromJson("{ nope", &back, &error) && !error.empty());
    Check("json: another version", !FromJson("{ \"version\": 2 }", &back, &error));
    Check("json: an unknown option is the game's own",
          FromJson("{ \"version\": 1, \"current\": { \"hair\": \"mohawk\", \"look\": \"hunter\" } }", &back, &error,
                   &skipped) &&
              skipped == 1 && back.current.at(Row::Hair) == 0 && back.current.at(Row::Look) == OptionIndex(Row::Look, "hunter"));
}

void Previews() {
    // The view at the eyes: looking along +x (yaw 0), the body at the origin facing +x as well.
    float view[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 165, 1};
    const float root[3] = {0, 0, 0};
    Preview p;
    Check("preview: latched", Latch(view, root, 0.0f, 220.0f, 40.0f, 0.0f, &p));
    float m[16];
    for (int i = 0; i < 16; ++i) m[i] = view[i];
    ApplyPreview(p, m);
    Check("preview: in front of the body, at the eyes' height", Near(m[12], 220.0f) && Near(m[13], 0.0f) && Near(m[14], 165.0f));
    // The body, from the new eye, is 40 degrees left of the view's forward.
    const float to[2] = {root[0] - m[12], root[1] - m[13]};
    const float body = std::atan2(to[1], to[0]);
    const float gaze = std::atan2(m[1], m[0]);
    Check("preview: the body 40 deg left of the gaze", Near(std::remainder(body - gaze, 2.0f * kPi), 40.0f * kPi / 180.0f));
    // A head turned and moved after the latch: the same rigid move (the player's head still works).
    float moved[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 10, 0, 170, 1};  // turned 90 left, 10 cm forward, 5 up
    ApplyPreview(p, moved);
    const float dx = moved[12] - m[12], dy = moved[13] - m[13];
    Check("preview: the head's move kept its size", Near(std::sqrt(dx * dx + dy * dy), 10.0f) && Near(moved[14], 170.0f));
    const float turned = std::atan2(moved[1], moved[0]);
    Check("preview: the head's turn kept", Near(std::remainder(turned - gaze, 2.0f * kPi), kPi / 2.0f));
    // The body turned, the view elsewhere: still in front of it.
    float other[16] = {0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 500, 300, 160, 1};  // looking along -y
    const float there[3] = {500, 300, 0};
    Check("preview: latched again", Latch(other, there, 1.0f, 250.0f, -30.0f, 0.0f, &p));
    ApplyPreview(p, other);
    Check("preview: 250 cm along the body's front",
          Near(other[12], 500.0f + std::cos(1.0f) * 250.0f) && Near(other[13], 300.0f + std::sin(1.0f) * 250.0f));
    const float b2 = std::atan2(there[1] - other[13], there[0] - other[12]);
    const float g2 = std::atan2(other[1], other[0]);
    Check("preview: the body 30 deg right", Near(std::remainder(b2 - g2, 2.0f * kPi), -30.0f * kPi / 180.0f));
    Check("preview: rows stay unit", Near(other[0] * other[0] + other[1] * other[1] + other[2] * other[2], 1.0f));
    const float nan = std::nanf("");
    Check("preview: no facing, no latch", !Latch(view, root, nan, 220.0f, 40.0f, 0.0f, &p));
    Check("preview: no orbit, no latch", !Latch(view, root, 0.0f, 220.0f, 40.0f, nan, &p));
}

// The 3/4 view (preview_orbit) and the walk round with a stick.
// The current armour (the Look row's default): no outfit piece hidden, whatever else is chosen.
void CurrentArmour() {
    const Config c;
    Check("armour: the default look is the current armour", Look{}.at(Row::Look) == 0 &&
                                                                std::string(kLooks[0].label) == "Current armour" &&
                                                                std::string(kLooks[0].key) == "own");
    const Options hair = OptionsOf(Row::Hair), beard = OptionsOf(Row::Beard), mask = OptionsOf(Row::Mask),
                  helmet = OptionsOf(Row::Helmet);
    // Each option of each head row, with the other head rows at their game's, first, "none" and
    // last option (every combination of all would be 230 000 plans).
    bool none = true;
    const Options rows[] = {hair, beard, mask, helmet};
    const Row keys[] = {Row::Hair, Row::Beard, Row::Mask, Row::Helmet};
    for (int r = 0; r < 4; ++r) {
        for (int i = 0; i < rows[r].count; ++i) {
            for (int other = 0; other < 3; ++other) {
                Look l;
                for (int k = 0; k < 4; ++k) {
                    const int pick = other == 0 ? 0 : other == 1 ? 1 : rows[k].count - 1;
                    l.pick[static_cast<int>(keys[k])] = pick;
                }
                l.pick[static_cast<int>(keys[r])] = i;
                for (const GroupWant& g : Plan(l, c)) {
                    if (PartOf(g.mesh) == Part::Outfit || PartOf(g.mesh) == Part::Body) none = false;
                }
            }
        }
    }
    Check("armour: with the current armour no outfit or body group is ever in the plan", none);
    Look classLook;
    classLook.pick[static_cast<int>(Row::Look)] = OptionIndex(Row::Look, "samurai_ink");
    int hidden = 0;
    for (const GroupWant& g : Plan(classLook, c)) {
        if (PartOf(g.mesh) == Part::Outfit && g.want == Want::Hide) ++hidden;
    }
    Check("armour: a class look is what hides the worn armour", hidden > 100);
}

void Orbits() {
    float view[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 165, 1};
    const float root[3] = {0, 0, 0};
    Preview p;
    Check("orbit: latched at 35 deg", Latch(view, root, 0.0f, 220.0f, 40.0f, 35.0f, &p));
    float m[16];
    for (int i = 0; i < 16; ++i) m[i] = view[i];
    ApplyPreview(p, m);
    const float at = 35.0f * kPi / 180.0f;
    Check("orbit: 220 cm out, 35 deg round to the body's left, the eyes' height",
          Near(m[12], std::cos(at) * 220.0f) && Near(m[13], std::sin(at) * 220.0f) && Near(m[14], 165.0f));
    const float body = std::atan2(root[1] - m[13], root[0] - m[12]);
    const float gaze = std::atan2(m[1], m[0]);
    Check("orbit: the body still 40 deg left of the gaze", Near(std::remainder(body - gaze, 2.0f * kPi), 40.0f * kPi / 180.0f));
    // Behind the body (180): the view on its back side.
    Check("orbit: latched behind", Latch(view, root, 0.0f, 200.0f, 0.0f, 180.0f, &p));
    for (int i = 0; i < 16; ++i) m[i] = view[i];
    ApplyPreview(p, m);
    Check("orbit: behind the body, looking at it", Near(m[12], -200.0f) && Near(m[13], 0.0f, 0.05f) && Near(m[0], 1.0f));

    Check("orbit: a push right adds a step", Near(OrbitAfter(35.0f, 1), 80.0f));
    Check("orbit: a push left takes one away", Near(OrbitAfter(35.0f, -1), -10.0f));
    Check("orbit: kept in -180..180", Near(OrbitAfter(170.0f, 1), -145.0f) && Near(OrbitAfter(-170.0f, -1), 145.0f));
    Check("orbit: 180 stays 180", Near(OrbitAfter(135.0f, 1), 180.0f));
    // Facing the body from the orbit, a push right walks the view to its own right: from 0 (in
    // front, looking back along -x; game space +y is left) the view's right is +y, where the
    // orbit grows.
    float v0[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 165, 1};
    Preview a, b;
    Latch(v0, root, 0.0f, 200.0f, 0.0f, 0.0f, &a);
    Latch(v0, root, 0.0f, 200.0f, 0.0f, OrbitAfter(0.0f, 1), &b);
    float ma[16], mb[16];
    for (int i = 0; i < 16; ++i) ma[i] = mb[i] = v0[i];
    ApplyPreview(a, ma);
    ApplyPreview(b, mb);
    // ma looks at the body along -x: its right (game space, y left) is -(left row) = -(ma[4..6]).
    const float right[2] = {-ma[4], -ma[5]};
    const float moved[2] = {mb[12] - ma[12], mb[13] - ma[13]};
    Check("orbit: a push right walks to the view's own right", right[0] * moved[0] + right[1] * moved[1] > 0.0f);

    Flick f;
    Check("flick: a stick held at the start is not a step", f.Update(0.9f, 0.0f) == 0);
    Check("flick: armed once back", f.Update(0.1f, 0.0f) == 0);
    Check("flick: a push right", f.Update(0.8f, 0.1f) == 1);
    Check("flick: held is one step", f.Update(1.0f, 0.0f) == 0 && f.Update(0.5f, 0.0f) == 0);
    Check("flick: back, then left", f.Update(0.0f, 0.0f) == 0 && f.Update(-0.75f, 0.2f) == -1);
    f.Update(0.0f, 0.0f);
    Check("flick: up and down are the menu's, not a step", f.Update(0.75f, 0.9f) == 0);
    Check("flick: half a push is none", f.Update(0.5f, 0.0f) == 0);
    Check("flick: not a number is none", f.Update(std::nanf(""), 0.0f) == 0);
    f.Reset();
    Check("flick: after a reset, wait for the stick to come back", f.Update(0.9f, 0.0f) == 0);
}

// The VR menu's near stop while the page is shown, its step up, and the menu's pause helpers.
void Times() {
    Config c = ParseConfig("preview_time 0.02\npreview_orbit -60\n", true);
    Check("time: read", Near(c.timeScale, 0.02f, 1e-6f) && Near(c.orbitDeg, -60.0f) && c.unknown == 0);
    c = ParseConfig("preview_time 0\npreview_orbit 400\n", true);
    Check("time: kept in its range", Near(c.timeScale, kLeastTimeScale, 1e-6f) && Near(c.orbitDeg, kMostOrbitDeg));
    c = ParseConfig("preview_time 3\npreview_time nan\n", true);
    Check("time: the most, a word not a number refused", Near(c.timeScale, kMostTimeScale, 1e-6f) && c.unknown == 1);
    const Config d;
    Check("time: the defaults (a near stop, a 3/4 view)", Near(d.timeScale, 0.01f, 1e-6f) && Near(d.orbitDeg, 35.0f));
    Check("time: the near stop", Near(PreviewTime(d, false), 0.01f, 1e-6f));
    Check("time: stepped up to Mushin's", Near(PreviewTime(d, true), kKnownPosingScale, 1e-6f));
    Config off = d;
    off.preview = false;
    Check("time: no preview, the full stop", PreviewTime(off, false) == 0.0f);
    off = d;
    off.on = false;
    Check("time: creator off, the full stop", PreviewTime(off, true) == 0.0f);
    Config big = d;
    big.timeScale = 0.2f;
    Check("time: a time over Mushin's is kept", Near(PreviewTime(big, true), 0.2f, 1e-6f));
    Check("time: step up after the wait with no camera", StepUp(d, false, kNoCameraMs, kNoCameraMs));
    Check("time: not before the wait", !StepUp(d, false, kNoCameraMs - 1, kNoCameraMs));
    Check("time: not with the camera posing", !StepUp(d, false, 5000, 10));
    Check("time: once", !StepUp(d, true, 5000, 5000));
    Check("time: not when already over Mushin's", !StepUp(big, false, 5000, 5000));

    namespace mu = tsv::mushin;
    Check("menu pause: a near stop kept", Near(mu::MenuPauseScale(0.01f), 0.01f, 1e-6f));
    Check("menu pause: 0, too small, too big or not a number is the full stop",
          mu::MenuPauseScale(0.0f) == 0.0f && mu::MenuPauseScale(0.0001f) == 0.0f && mu::MenuPauseScale(0.5f) == 0.0f &&
              mu::MenuPauseScale(std::nanf("")) == 0.0f);
    Check("menu pause: from the XR thread once the game's is quiet", mu::MenuScaleFromHere(true, 0.01f, 0.0f, 200));
    Check("menu pause: not while the game's thread still looks", !mu::MenuScaleFromHere(true, 0.01f, 0.0f, 20));
    Check("menu pause: not without the pause", !mu::MenuScaleFromHere(false, 0.01f, 1.0f, 5000));
    Check("menu pause: not when already there", !mu::MenuScaleFromHere(true, 0.01f, 0.01f, 5000));
    Check("menu pause: back to the full stop from here too", mu::MenuScaleFromHere(true, 0.0f, 0.01f, 5000));
    // The let-go (09:28:13: Back put 0.00, Resume 0.9 s later, the slot never let go).
    Check("menu let-go: from here once the game's thread is quiet", mu::MenuReleaseFromHere(false, true, 920));
    Check("menu let-go: not while the game's thread still looks", !mu::MenuReleaseFromHere(false, true, 40));
    Check("menu let-go: not while the pause is on", !mu::MenuReleaseFromHere(true, true, 5000));
    Check("menu let-go: not when the slot is no longer the menu's", !mu::MenuReleaseFromHere(false, false, 5000));

    // KeepPlayView for the rest of an opening: Back from the page never drops to 0.
    float kept = 0.0f;
    Check("keep: the main page before the creator's, a full stop", im::KeepFor(true, 0.0f, &kept) == 0.0f);
    Check("keep: the creator's page, the near stop", Near(im::KeepFor(true, 0.01f, &kept), 0.01f, 1e-6f));
    Check("keep: back to the main page, still the near stop", Near(im::KeepFor(true, 0.0f, &kept), 0.01f, 1e-6f));
    Check("keep: closed, none, and forgotten", im::KeepFor(false, 0.0f, &kept) == 0.0f && kept == 0.0f);
    Check("keep: the next opening's main page, a full stop again", im::KeepFor(true, 0.0f, &kept) == 0.0f);
    Check("keep: a bigger near stop wins (the step up)", Near(im::KeepFor(true, 0.1f, &kept), 0.1f, 1e-6f) &&
                                                         Near(im::KeepFor(true, 0.01f, &kept), 0.1f, 1e-6f));
}

// The VR body with every look: the head hide knows every head piece the creator can show (the
// rule of tools/headwear_keys.py), and the rig line.
void Bodies() {
    int counts[5] = {};
    int headish = 0, covered = 0;
    for (int i = 0; i < kHeroMeshCount; ++i) {
        const std::string_view m = kHeroMeshes[i];
        const HideAs h = HeadHideOf(m);
        ++counts[static_cast<int>(h)];
        const Part part = PartOf(m);
        const bool head = part == Part::Hair || part == Part::Beard || part == Part::Mask || part == Part::Head;
        if (head) {
            ++headish;
            if (h != HideAs::None) ++covered;
            else std::printf("  not hidden in first person: %s\n", kHeroMeshes[i]);
        }
        if (part == Part::Outfit && h != HideAs::None) std::printf("  an outfit piece hidden as head: %s\n", kHeroMeshes[i]);
        if (part == Part::Outfit) Check("bodies: no outfit piece is taken for the head", h == HideAs::None);
    }
    Check("bodies: every hair, beard, mask and head piece is hidden through the eyes", headish > 0 && covered == headish);
    // The same file counts as HeadwearKeys.h's header (face 1, hair 16, mask 49, helmet 69).
    Check("bodies: the head hide's file counts", counts[static_cast<int>(HideAs::Face)] == 1 &&
                                                     counts[static_cast<int>(HideAs::Hair)] == 16 &&
                                                     counts[static_cast<int>(HideAs::Mask)] == 49 &&
                                                     counts[static_cast<int>(HideAs::Helmet)] == 69);
    for (int r = 0; r < kRows; ++r) {
        const Row row = static_cast<Row>(r);
        if (row == Row::Look || row == Row::Sounds) continue;
        const Options o = OptionsOf(row);
        for (int i = 0; i < o.count; ++i) {
            std::string meshes = o.list[i].meshes;
            size_t from = 0;
            while (from < meshes.size()) {
                size_t to = meshes.find(' ', from);
                if (to == std::string::npos) to = meshes.size();
                const std::string m = meshes.substr(from, to - from);
                from = to + 1;
                if (m.empty()) continue;
                if (HeadHideOf(m) == HideAs::None) std::printf("  %s option %s: %s not hidden\n", RowKey(row), o.list[i].key, m.c_str());
                Check("bodies: a hair, beard or mask option's meshes are hidden through the eyes", HeadHideOf(m) != HideAs::None);
            }
        }
    }
    Check("bodies: the rule's words", HeadHideOf("hero_samurai_ronin_straw_hat1") == HideAs::Helmet &&
                                          HeadHideOf("hero_mask_kibafudo_hair") == HideAs::Mask &&
                                          HeadHideOf("hero_hair_cat_mask") == HideAs::Hair &&
                                          HeadHideOf("hero_ghost_mask_prop") == HideAs::None &&
                                          HeadHideOf("hero_head") == HideAs::Face &&
                                          HeadHideOf("hero_samurai_armor_legends_ash") == HideAs::None &&
                                          HeadHideOf("hero_hathaway") == HideAs::None);
    Check("bodies: Jin's rig", std::string(RigVerdict(655)).find("Jin's own") == 0);
    Check("bodies: another rig", std::string(RigVerdict(658)).find("NOT") == 0 && std::string(RigVerdict(-1)) == "not read");
}

// The log's lists: names in pieces a log line holds, and which pieces of an option are on the model.
void LogLists() {
    Check("log: a short name", ShortName("hero_hair_beard") == "hair_beard" && ShortName("x") == "x");
    Check("log: no names, no piece", JoinChunks({}, 50).empty());
    const std::vector<std::string> names = {"aaaa", "bbbb", "cccc", "dddd"};
    const std::vector<std::string> one = JoinChunks(names, 100);
    Check("log: one piece when it fits", one.size() == 1 && one[0] == "aaaa, bbbb, cccc, dddd");
    const std::vector<std::string> two = JoinChunks(names, 12);
    Check("log: cut where a name would not fit", two.size() == 2 && two[0] == "aaaa, bbbb" && two[1] == "cccc, dddd");
    Check("log: a long name a piece of its own", JoinChunks({"a", "0123456789", "b"}, 5).size() == 3);
    // 311 names in pieces of 1700: each piece under a log line's 2048.
    std::vector<std::string> all;
    for (int i = 0; i < kHeroMeshCount; ++i) all.push_back(ShortName(kHeroMeshes[i]));
    bool small = true;
    size_t joined = 0;
    for (const std::string& piece : JoinChunks(all, 1700)) {
        small = small && piece.size() <= 1700;
        joined += piece.size();
    }
    Check("log: every hero mesh in pieces under a line", small && joined > 3000);
    const auto onModel = [](const std::string& m) { return m.find("oni_mask") == std::string::npos; };
    const Coverage none = CoverageOf("hero_oni_mask_01 hero_oni_mask_02", onModel);
    const Coverage part = CoverageOf("hero_mask_kitsune hero_oni_mask_02", onModel);
    const Coverage whole = CoverageOf("hero_mask_kitsune", onModel);
    const Coverage empty = CoverageOf("", onModel);
    Check("coverage: none on the model", none.None() && !none.Partly() && none.missing.size() == 2);
    Check("coverage: in part", part.Partly() && !part.None() && part.missing.size() == 1 &&
                                   part.missing[0] == "hero_oni_mask_02");
    Check("coverage: whole", !whole.None() && !whole.Partly());
    Check("coverage: an option with no meshes is neither", empty.meshes == 0 && !empty.None() && !empty.Partly());
    // The config's `set` for every row that shows meshes, never for the game's, none or hidden.
    const Config c = ParseConfig("set helmet sakai_3 hero_sakai_armor_rank3_helmet\nset beard menpo hero_mask_half_menpo\n"
                                 "set mask none hero_mask_cat\nset sounds hunter x\nset beard hidden x\n",
                                 true);
    Check("config: `set` for a helmet and a beard mask", c.sets.size() == 2 && c.sets[0].row == Row::Helmet &&
                                                             c.sets[1].row == Row::Beard && c.unknown == 3);
}

}  // namespace

// The game hero's efforts and breaths (HeroGrunts.h): the watched events, what is dropped, the words.
void Grunts() {
    namespace hg = tsv::herogrunts;
    bool unique = true;
    for (int i = 0; i < hg::kWatchedCount; ++i) {
        for (int j = i + 1; j < hg::kWatchedCount; ++j) unique = unique && hg::kWatched[i].event != hg::kWatched[j].event;
    }
    Check("grunts: the watched events are unique", unique);
    // Exactly these are dropped by default (the bank `hero`'s plays on the voice and breathing buses).
    const uint32_t dropped[] = {0x8000A271, 0x6D0BA721, 0x53FBFBA5, 0xACBA3B79, 0x4D89B393};
    int drops = 0;
    for (const hg::Watched& w : hg::kWatched) drops += hg::Drops(hg::Mode::Off, w.kind) ? 1 : 0;
    bool listed = drops == static_cast<int>(sizeof(dropped) / sizeof(dropped[0]));
    for (const uint32_t e : dropped) listed = listed && hg::Find(e) >= 0 && hg::Drops(hg::Mode::Off, hg::kWatched[hg::Find(e)].kind);
    Check("grunts: off drops the hero's 1 effort and 4 breath events, nothing else", listed);
    Check("grunts: breaths drops only the effort",
          hg::Drops(hg::Mode::Breaths, hg::Kind::Effort) && !hg::Drops(hg::Mode::Breaths, hg::Kind::Breath));
    bool onKeeps = true;
    for (const hg::Watched& w : hg::kWatched) onKeeps = onKeeps && !hg::Drops(hg::Mode::On, w.kind);
    Check("grunts: on drops nothing", onKeeps);
    bool kept = true;
    for (const hg::Kind k : {hg::Kind::Stop, hg::Kind::Foley, hg::Kind::VoiceFile, hg::Kind::Other, hg::Kind::Horse,
                             hg::Kind::ClassEffort}) {
        kept = kept && !hg::Drops(hg::Mode::Off, k) && !hg::Drops(hg::Mode::Breaths, k);
    }
    Check("grunts: stops, foley, voice files, the horse and the class effort are never dropped", kept);
    Check("grunts: round 1's layer is the horse's, kept",
          hg::Find(0xD8314EB4) >= 0 && hg::kWatched[hg::Find(0xD8314EB4)].kind == hg::Kind::Horse);
    Check("grunts: an unwatched event", hg::Find(0x12345678) < 0 && hg::Find(0) < 0);
    // The bank's name and the buses' names are their FNV ids (Wwise's GetIDFromString).
    Check("grunts: the bank `hero`", tsv::gamesound::WwiseId("hero") == 0xBE8866A9u);
    Check("grunts: the buses `horse`, `breathing`, `exert_hero`", tsv::gamesound::WwiseId("horse") == 0xE5C44E60u &&
                                                                     tsv::gamesound::WwiseId("breathing") == 0x0E398E4Du &&
                                                                     tsv::gamesound::WwiseId("exert_hero") == 0xACD3E5DCu);
    hg::Tally t;
    Check("grunts: an empty tally is quiet", !t.Any());
    t.posted[hg::Find(0x8000A271)] = 3;
    t.dropped[hg::Find(0x8000A271)] = 3;
    t.posted[hg::Find(0x659941B8)] = 2;
    const std::string line = hg::TallyLine(t, 60);
    Check("grunts: the tally line", t.Any() && line.find("in 60 s the watched events: 3 dropped (8000A271 effort x3)") == 0 &&
                                        line.find("2 kept (659941B8 foley x2)") != std::string::npos);
    // creator.txt `grunts`.
    Check("grunts: off by default", Config{}.grunts == hg::Mode::Off && ParseConfig("", false).grunts == hg::Mode::Off &&
                                        ParseConfig("on\n", true).grunts == hg::Mode::Off);
    Check("grunts: words", ParseConfig("grunts on\n", true).grunts == hg::Mode::On &&
                               ParseConfig("grunts breaths\n", true).grunts == hg::Mode::Breaths &&
                               ParseConfig("grunts off\n", true).grunts == hg::Mode::Off &&
                               ParseConfig("grunts loud\n", true).unknown == 1);
    Check("grunts: creator off is the game's own", GruntsMode(ParseConfig("off\n", true)) == hg::Mode::On &&
                                                       GruntsMode(Config{}) == hg::Mode::Off);
}

// The tokens of a byte pattern ("48 8D 15 ?? ..."): their count, and whether `field`..`field+3` are wildcards.
int PatternTokens(const char* p, int field, bool* wild) {
    int n = 0;
    *wild = true;
    for (const char* s = p; *s;) {
        while (*s == ' ') ++s;
        if (!*s) break;
        const bool q = s[0] == '?';
        if (n >= field && n < field + 4) *wild = *wild && q;
        ++n;
        while (*s && *s != ' ') ++s;
    }
    return n;
}

// The class's own efforts (ClassSounds.h): the ids, the code's patterns, the free slot, the request's
// decisions, the post's gate, the tally, creator.txt's word.
void ClassSounds_() {
    namespace cs = tsv::classsounds;
    namespace hg = tsv::herogrunts;
    using tsv::gamesound::WwiseId;
    Check("class sounds: the switch ids are the names' FNV ids",
          cs::kHeroPlayer == WwiseId("hero_player") && cs::kLocal == WwiseId("local") &&
              cs::kArchetype == WwiseId("hero_legends_archetype"));
    Check("class sounds: the four values are warrior, hunter, strategist, assassin",
          cs::ArchetypeValue(1) == WwiseId("warrior") && cs::ArchetypeValue(2) == WwiseId("hunter") &&
              cs::ArchetypeValue(3) == WwiseId("strategist") && cs::ArchetypeValue(4) == WwiseId("assassin"));
    Check("class sounds: no class, no value", cs::ArchetypeValue(0) == 0 && cs::ArchetypeValue(5) == 0 &&
                                                   cs::ArchetypeValue(-1) == 0);
    Check("class sounds: the class order is the voices' (Samurai, Hunter, Ronin, Assassin)",
          cs::kClassCount == tsv::herovoice::kClassCount &&
              std::string(cs::ArchetypeName(3)).find("Ronin") != std::string::npos);
    Check("class sounds: the effort is the watched class effort, never dropped",
          hg::Find(cs::kClassEffort) >= 0 && hg::kWatched[hg::Find(cs::kClassEffort)].kind == hg::Kind::ClassEffort &&
              !hg::Drops(hg::Mode::Off, hg::Kind::ClassEffort));
    Check("class sounds: the package hashes", cs::kPackHash == tsv::legendsbridge::NameHash("legends_mode_sound.sprig") &&
                                                   cs::kStoryPackHash ==
                                                       tsv::legendsbridge::NameHash("single_player_sound.sprig"));
    Check("class sounds: after the audio manager's request, a category AddPackToReq takes",
          cs::kPriority > cs::kAudioPriority && cs::kSoundCategory < cs::kCategories);
    bool wild = false;
    Check("class sounds: the limits' pattern", PatternTokens(cs::kLimitPattern, cs::kLimitField, &wild) ==
                                                    static_cast<int>(cs::kLimitSize) &&
                                                wild && cs::kLimitField + 4 == cs::kLimitEnd);
    Check("class sounds: the pool's pattern", PatternTokens(cs::kPoolPattern, cs::kPoolField, &wild) ==
                                                   static_cast<int>(cs::kPoolSize) &&
                                               wild && cs::kPoolField + 4 == cs::kPoolEnd);
    bool wild2 = false;
    Check("class sounds: the warp's pattern",
          PatternTokens(cs::kWarpPattern, cs::kWarpMgrField, &wild) == static_cast<int>(cs::kWarpSize) && wild &&
              PatternTokens(cs::kWarpPattern, cs::kWarpCallField, &wild2) == static_cast<int>(cs::kWarpSize) && wild2 &&
              cs::kWarpMgrField + 4 == cs::kWarpMgrEnd && cs::kWarpCallField + 4 == cs::kWarpCallEnd);
    Check("class sounds: the limits are the pool config's +2", cs::LimitsAgree(0x1CF3E82, 0x1CF3E80) &&
                                                                 !cs::LimitsAgree(0x1CF3E82, 0x1CF3E82) &&
                                                                 !cs::LimitsAgree(0, 0));
    // The free slot.
    const char* why = "";
    Check("slot: a limit of 1 with the story's package: no", !cs::SlotFree(1, 1, &why));
    Check("slot: a limit of 2 with the story's package: yes", cs::SlotFree(2, 1, &why));
    Check("slot: a limit of 2 with two others: no", !cs::SlotFree(2, 2, &why));
    Check("slot: unreadable limits: no", !cs::SlotFree(0, 1, &why) && !cs::SlotFree(0xFFFF, 1, &why) &&
                                             !cs::SlotFree(-1, 1, &why));
    Check("slot: nobody holding the story's package: not now", !cs::SlotFree(4, 0, &why));
    // The request's decisions.
    cs::Input ok;
    ok.wanted = ok.playing = ok.guardOk = ok.found = ok.listed = ok.modeStory = ok.audioFirst = ok.slotFree =
        ok.flowOk = true;
    cs::Decision d = cs::Decide(cs::State::Off, ok);
    Check("decide: every check passed: the request", d.act == cs::Do::Request && d.next == cs::State::Held);
    cs::Input in = ok;
    in.playing = false;
    d = cs::Decide(cs::State::Off, in);
    Check("decide: not playing: nothing yet", d.act == cs::Do::Nothing && d.next == cs::State::Off);
    in = ok;
    in.flowOk = false;
    in.slotFree = false;  // not read while the flow waits
    d = cs::Decide(cs::State::Off, in);
    Check("decide: the flow waits", d.act == cs::Do::Wait && d.next == cs::State::Off);
    bool refused = true;
    for (int k = 0; k < 6; ++k) {
        in = ok;
        bool* fields[] = {&in.guardOk, &in.found, &in.listed, &in.modeStory, &in.audioFirst, &in.slotFree};
        *fields[k] = false;
        d = cs::Decide(cs::State::Off, in);
        refused = refused && d.act == cs::Do::Refuse && d.next == cs::State::Refused;
    }
    Check("decide: each failed check refuses", refused);
    d = cs::Decide(cs::State::Held, ok);
    Check("decide: held stays held", d.act == cs::Do::Nothing && d.next == cs::State::Held);
    in = ok;
    in.modeStory = false;
    d = cs::Decide(cs::State::Held, in);
    Check("decide: the mode changes: dropped for good", d.act == cs::Do::Drop && d.next == cs::State::Refused);
    in = ok;
    in.wanted = false;
    d = cs::Decide(cs::State::Held, in);
    Check("decide: no class: dropped", d.act == cs::Do::Drop && d.next == cs::State::Off);
    d = cs::Decide(cs::State::Refused, ok);
    Check("decide: refused stays refused", d.act == cs::Do::Nothing && d.next == cs::State::Refused);
    d = cs::Decide(cs::State::Refused, in);
    Check("decide: refused, then no class: forgotten", d.act == cs::Do::Forget && d.next == cs::State::Off);
    in = ok;
    in.playing = false;
    d = cs::Decide(cs::State::Held, in);
    Check("decide: a held request is not dropped by a load", d.act == cs::Do::Nothing && d.next == cs::State::Held);
    // The post's gate.
    Check("post: the game's own just now", cs::GameOwnRecent(1100, 1000) && !cs::GameOwnRecent(1300, 1000) &&
                                               !cs::GameOwnRecent(1000, 0) && !cs::GameOwnRecent(900, 1000));
    cs::Tally t;
    Check("post: an empty tally is quiet", !t.Any());
    t.asked = 3;
    t.played = 2;
    t.notPlayed = 1;
    Check("post: the tally line", t.Any() && cs::TallyLine(t, 60).find("in 60 s the class efforts: 3 asked") == 0 &&
                                      cs::TallyLine(t, 60).find("2 PLAYED, 1 not played") != std::string::npos);
    // creator.txt `classsounds`.
    Check("classsounds: off by default", Config{}.classSounds == 0 && ParseConfig("on\n", true).classSounds == 0 &&
                                             !ClassSoundsOn(Config{}) && ClassSoundsMode(Config{}) == 0);
    Check("classsounds: on is our bank, pack the request", ParseConfig("classsounds on\n", true).classSounds == 1 &&
                                                               ParseConfig("classsounds bank\n", true).classSounds == 1 &&
                                                               ParseConfig("classsounds pack\n", true).classSounds == 2 &&
                                                               ClassSoundsMode(ParseConfig("classsounds pack\n", true)) == 2 &&
                                                               ClassSoundsMode(ParseConfig("classsounds pack\ngrunts on\n", true)) == 0);
    Check("classsounds: the words", ParseConfig("classsounds on\n", true).classSounds != 0 &&
                                        ParseConfig("classsounds off\n", true).classSounds == 0 &&
                                        ParseConfig("classsounds loud\n", true).unknown == 1);
    Check("classsounds: on with the creator, the Sounds row and the effort dropped",
          ClassSoundsOn(ParseConfig("classsounds on\n", true)) &&
              ClassSoundsOn(ParseConfig("classsounds on\ngrunts breaths\n", true)) &&
              !ClassSoundsOn(ParseConfig("classsounds on\ngrunts on\n", true)) &&
              !ClassSoundsOn(ParseConfig("classsounds on\nsounds off\n", true)) &&
              !ClassSoundsOn(ParseConfig("classsounds on\noff\n", true)));
}

// --- The class efforts' own bank (ClassBank.h): a whole archive made in memory, read back ---------------

namespace cbt {
namespace cb = tsv::classbank;
void P32(std::vector<uint8_t>* o, uint32_t v) { cb::Put32(o, v); }
void PBE(std::vector<uint8_t>* o, uint64_t v, int n) {
    for (int i = n - 1; i >= 0; --i) o->push_back(static_cast<uint8_t>(v >> (8 * i)));
}
void Chunk(std::vector<uint8_t>* o, const char* tag, const std::vector<uint8_t>& payload) {
    cb::PutTag(o, tag, static_cast<uint32_t>(payload.size()));
    o->insert(o->end(), payload.begin(), payload.end());
}
// LZ4: one literal-only sequence (a valid last sequence).
std::vector<uint8_t> Lz4Literals(const std::vector<uint8_t>& in) {
    std::vector<uint8_t> o;
    const size_t n = in.size();
    o.push_back(static_cast<uint8_t>((n >= 15 ? 15 : n) << 4));
    if (n >= 15) {
        size_t rest = n - 15;
        while (rest >= 255) {
            o.push_back(255);
            rest -= 255;
        }
        o.push_back(static_cast<uint8_t>(rest));
    }
    o.insert(o.end(), in.begin(), in.end());
    return o;
}
struct Archive {
    std::vector<uint8_t> file;
    std::vector<uint8_t> mediaBytes[cb::kExpectedMedia];
};
// `breakWhat`: 0 none, 1 a wrong MD5, 2 a compressed block, 3 an object missing, 4 an object's type wrong.
Archive Make(int breakWhat) {
    Archive a;
    // The structure bank: every wanted object, plus two of no interest.
    std::vector<uint8_t> hirc;
    int count = 0, sound = 0;
    auto obj = [&](uint8_t type, const std::vector<uint8_t>& body) {
        hirc.push_back(type);
        P32(&hirc, static_cast<uint32_t>(body.size()));
        hirc.insert(hirc.end(), body.begin(), body.end());
        ++count;
    };
    obj(2, {0x11, 0x11, 0x11, 0x11, 1, 0, 4, 0, 0, 0x99, 0x99, 0x99, 0x99, 0, 0, 0, 0});
    for (int k = 0; k < cb::kObjectCount; ++k) {
        if (breakWhat == 3 && k == 7) continue;
        std::vector<uint8_t> body;
        P32(&body, cb::kObjects[k].id);
        uint8_t type = cb::kObjects[k].type;
        if (breakWhat == 4 && k == 9) type = 5;
        if (cb::kObjects[k].type == 2) {
            P32(&body, cb::kVorbis);
            body.push_back(0);
            P32(&body, 0x5000 + (sound++ % cb::kExpectedMedia));  // 44 sounds over 22 media
            P32(&body, 100);
            body.resize(48, 0xAB);
        } else {
            body.resize(20, static_cast<uint8_t>(k));
        }
        obj(type, body);
    }
    obj(4, {0x22, 0x22, 0x22, 0x22, 1, 0x33, 0x33, 0x33, 0x33});
    std::vector<uint8_t> hp;
    P32(&hp, static_cast<uint32_t>(count));
    hp.insert(hp.end(), hirc.begin(), hirc.end());
    std::vector<uint8_t> sb, bk;
    P32(&bk, cb::kBankVersion);
    P32(&bk, cb::kStructBank);
    P32(&bk, 0x17705D3E);
    P32(&bk, 16);
    P32(&bk, 0x51F);
    P32(&bk, 0);
    Chunk(&sb, "BKHD", bk);
    Chunk(&sb, "HIRC", hp);
    // The media bank: the 22 wanted media and 3 others, 16-aligned in DATA.
    std::vector<uint8_t> didx, data;
    for (int k = 0; k < cb::kExpectedMedia + 3; ++k) {
        while (data.size() % 16) data.push_back(0);
        std::vector<uint8_t> m(37 + k * 13);
        for (size_t j = 0; j < m.size(); ++j) m[j] = static_cast<uint8_t>(k * 7 + j);
        const uint32_t id = k < cb::kExpectedMedia ? 0x5000u + k : 0x7000u + k;
        if (k < cb::kExpectedMedia) a.mediaBytes[k] = m;
        P32(&didx, id);
        P32(&didx, static_cast<uint32_t>(data.size()));
        P32(&didx, static_cast<uint32_t>(m.size()));
        data.insert(data.end(), m.begin(), m.end());
    }
    std::vector<uint8_t> mb, mk;
    P32(&mk, cb::kBankVersion);
    P32(&mk, cb::kMediaBank);
    P32(&mk, 0x17705D3E);
    P32(&mk, 16);
    P32(&mk, 0x51F);
    P32(&mk, 0);
    P32(&mk, 0);
    Chunk(&mb, "BKHD", mk);
    Chunk(&mb, "DIDX", didx);
    Chunk(&mb, "DATA", data);
    // The package: KCAP, the data start 0x18C, two records, the banks.
    std::vector<uint8_t> pk(0x600, 0);
    std::memcpy(pk.data(), "KCAP", 4);
    const uint32_t dataStart = 0x18C, mOff = 0x400, sOff = static_cast<uint32_t>(mOff + mb.size() + 0x40);
    std::memcpy(pk.data() + 0x28, &dataStart, 4);
    auto rec = [&](size_t at, uint64_t hash, uint32_t off, uint32_t size) {
        std::memcpy(pk.data() + at, &hash, 8);
        std::memcpy(pk.data() + at + 8, &off, 4);
        std::memcpy(pk.data() + at + 16, &size, 4);
    };
    rec(0x4A4, cb::kMediaRecord, mOff, static_cast<uint32_t>(mb.size()));
    rec(0x4E4, cb::kStructRecord, sOff, static_cast<uint32_t>(sb.size()));
    pk.resize(dataStart + mOff, 0);
    pk.insert(pk.end(), mb.begin(), mb.end());
    pk.resize(dataStart + sOff, 0);
    pk.insert(pk.end(), sb.begin(), sb.end());
    // The PSARC: a manifest entry and the package's, 64 KB blocks stored raw.
    const uint32_t bs = 65536, entries = 2;
    const uint64_t blocks = (pk.size() + bs - 1) / bs;
    std::vector<uint8_t> toc;
    for (int k = 0; k < 16; ++k) toc.push_back(0);
    PBE(&toc, 0, 4);
    PBE(&toc, 0, 5);
    PBE(&toc, 0, 5);
    uint8_t md5[16];
    std::memcpy(md5, cb::kEntryMd5, 16);
    if (breakWhat == 1) md5[3] ^= 1;
    toc.insert(toc.end(), md5, md5 + 16);
    PBE(&toc, 1, 4);
    PBE(&toc, pk.size(), 5);
    const size_t offsetField = toc.size();
    PBE(&toc, 0, 5);
    PBE(&toc, 0, 2);  // the manifest's block
    for (uint64_t b = 0; b < blocks; ++b) {
        const uint64_t raw = b + 1 < blocks ? bs : pk.size() - b * bs;
        PBE(&toc, breakWhat == 2 && b == 0 ? raw - 1 : (raw == bs ? 0 : raw), 2);
    }
    const uint32_t tocSize = static_cast<uint32_t>(32 + toc.size());
    std::vector<uint8_t> ps;
    ps.insert(ps.end(), {'P', 'S', 'A', 'R'});
    PBE(&ps, 0x00010004, 4);
    ps.insert(ps.end(), {'z', 'l', 'i', 'b'});
    PBE(&ps, tocSize, 4);
    PBE(&ps, 30, 4);
    PBE(&ps, entries, 4);
    PBE(&ps, bs, 4);
    PBE(&ps, 14, 4);
    const uint64_t pkAt = tocSize + 32;  // after a little gap
    for (int i = 4; i >= 0; --i) toc[offsetField + (4 - i)] = static_cast<uint8_t>(pkAt >> (8 * i));
    ps.insert(ps.end(), toc.begin(), toc.end());
    ps.resize(pkAt, 0);
    ps.insert(ps.end(), pk.begin(), pk.end());
    // The DSAR: the PSARC cut in two; the first chunk LZ4, the second stored.
    const size_t cut = ps.size() / 2;
    std::vector<uint8_t> c0(ps.begin(), ps.begin() + cut), c1(ps.begin() + cut, ps.end());
    const std::vector<uint8_t> z0 = Lz4Literals(c0);
    std::vector<uint8_t>& f = a.file;
    f.insert(f.end(), {'D', 'S', 'A', 'R'});
    P32(&f, 0x00010003);
    P32(&f, 2);
    P32(&f, 0x20 + 2 * 0x20);
    const uint64_t total = ps.size();
    f.resize(f.size() + 8);
    std::memcpy(f.data() + 16, &total, 8);
    f.resize(0x20, 0);
    const uint64_t z0At = 0x60, c1At = 0x60 + z0.size();
    auto entry = [&](uint64_t out, uint64_t in, uint32_t us, uint32_t cs, uint8_t kind) {
        const size_t at = f.size();
        f.resize(at + 0x20, 0);
        std::memcpy(f.data() + at, &out, 8);
        std::memcpy(f.data() + at + 8, &in, 8);
        std::memcpy(f.data() + at + 16, &us, 4);
        std::memcpy(f.data() + at + 20, &cs, 4);
        f[at + 24] = kind;
    };
    entry(0, z0At, static_cast<uint32_t>(c0.size()), static_cast<uint32_t>(z0.size()), 3);
    entry(cut, c1At, static_cast<uint32_t>(c1.size()), static_cast<uint32_t>(c1.size()), 0);
    f.insert(f.end(), z0.begin(), z0.end());
    f.insert(f.end(), c1.begin(), c1.end());
    return a;
}
cb::FileRead Reader(const std::vector<uint8_t>& file) {
    return [&file](uint64_t off, void* dst, size_t n) {
        if (off > file.size() || n > file.size() - off) return false;
        std::memcpy(dst, file.data() + off, n);
        return true;
    };
}
}  // namespace cbt

void ClassBank_() {
    namespace cb = tsv::classbank;
    // LZ4: a match that overlaps itself ("abc" then 9 more from 3 back).
    const uint8_t z[] = {0x35, 'a', 'b', 'c', 0x03, 0x00};
    uint8_t out[12] = {};
    Check("classbank: lz4 overlapping match", cb::Lz4Block(z, sizeof(z), out, 12) && std::memcmp(out, "abcabcabcabc", 12) == 0);
    const uint8_t bad[] = {0x35, 'a', 'b', 'c', 0x09, 0x00};
    Check("classbank: lz4 refuses an offset before the start", !cb::Lz4Block(bad, sizeof(bad), out, 12));
    Check("classbank: lz4 refuses a wrong size", !cb::Lz4Block(z, sizeof(z), out, 11));
    const uint8_t lit[] = {0x30, 'x', 'y'};
    Check("classbank: lz4 refuses a short literal run", !cb::Lz4Block(lit, sizeof(lit), out, 3));
    // The list: 58 objects, each once; 44 sounds, 1 event.
    int sounds = 0, events = 0;
    bool unique = true;
    for (int i = 0; i < cb::kObjectCount; ++i) {
        sounds += cb::kObjects[i].type == 2;
        events += cb::kObjects[i].type == 4;
        for (int j = i + 1; j < cb::kObjectCount; ++j) unique = unique && cb::kObjects[i].id != cb::kObjects[j].id;
    }
    Check("classbank: 58 objects, 44 sounds, the one event, each once",
          cb::kObjectCount == 58 && sounds == 44 && events == 1 && unique &&
              cb::kObjects[cb::kObjectCount - 1].id == tsv::classsounds::kClassEffort);
    Check("classbank: our bank's id", cb::kOurBank == tsv::gamesound::WwiseId("genko_class_efforts") &&
                                          cb::kOurBank != cb::kMediaBank && cb::kOurBank != cb::kStructBank);
    // The whole path on an archive made in memory.
    const cbt::Archive a = cbt::Make(0);
    const cb::Report r = cb::Make(cbt::Reader(a.file));
    Check("classbank: built from a DSAR > PSARC > KCAP > banks made in memory", r.ok);
    const char* why = "";
    Check("classbank: the built bank checks", r.ok && cb::Verify(r.bank.bytes, 58, 22, &why) && r.bank.objects == 58 &&
                                                  r.bank.media == 22 && r.entryIndex == 1);
    bool mediaSame = r.ok;
    if (r.ok) {
        std::vector<cb::Chunk> ch;
        uint32_t ver = 0, id = 0;
        mediaSame = cb::Chunks(r.bank.bytes.data(), r.bank.bytes.size(), &ch, &ver, &id) && ch.size() == 4;
        for (int k = 0; mediaSame && k < cb::kExpectedMedia; ++k) {
            const uint8_t* m = r.bank.bytes.data() + ch[1].at + k * 12;
            const uint32_t idk = cb::U32(m), off = cb::U32(m + 4), size = cb::U32(m + 8);
            const int which = static_cast<int>(idk - 0x5000);
            mediaSame = which >= 0 && which < cb::kExpectedMedia && size == a.mediaBytes[which].size() &&
                        std::memcmp(r.bank.bytes.data() + ch[2].at + off, a.mediaBytes[which].data(), size) == 0;
        }
        std::vector<cb::Object> objs;
        mediaSame = mediaSame && cb::Hirc(r.bank.bytes.data(), ch[3].at, ch[3].size, &objs) && objs.size() == 58;
        for (int k = 0; mediaSame && k < 58; ++k) mediaSame = objs[k].id == cb::kObjects[k].id && objs[k].type == cb::kObjects[k].type;
    }
    Check("classbank: every media byte for byte, every object in the list's order", mediaSame);
    const char* reasons[] = {"", "no legends_mode_sound", "stored compressed", "missing or not of its type",
                             "missing or not of its type"};
    bool refused = true;
    for (int b = 1; b <= 4; ++b) {
        const cbt::Archive x = cbt::Make(b);
        const cb::Report rx = cb::Make(cbt::Reader(x.file));
        refused = refused && !rx.ok && std::string(rx.why).find(reasons[b]) != std::string::npos;
    }
    Check("classbank: refused on a wrong entry, a compressed block, a missing object, a wrong type", refused);
    std::vector<uint8_t> junk(64, 0);
    Check("classbank: refused on a file that is not DSAR", !cb::Make(cbt::Reader(junk)).ok);
    Check("classsounds: the modes", static_cast<int>(tsv::classsounds::Mode::Bank) == 1 &&
                                        static_cast<int>(tsv::classsounds::Mode::Pack) == 2);
}

// The body bridge (creator.txt `body_live`, BodyBridge.h): the Body row's choice given in play
// through the game's own respawn (its autosave, then its load of auto.sav), once calm.
void Bridges() {
    namespace bb = tsv::bodybridge;
    Config c = ParseConfig("body_live\n", true);
    Check("bridge: creator.txt `body_live` read", c.bodyLive && c.unknown == 0);
    Check("bridge: on by default (the owner, 2026-12-18)", ParseConfig("", true).bodyLive && Config{}.bodyLive);
    Check("bridge: `body_live off` turns it off", !ParseConfig("body_live off\n", true).bodyLive &&
                                                     ParseConfig("body_live off\n", true).unknown == 0);
    Check("bridge: the page's line with it", BodyWaitLine(true, true) == "Woman: when the menu closes (a quick load)." &&
                                                 BodyWaitLine(false) == "Man: from the next load or death.");
    Check("bridge: the line fits the page", BodyWaitLine(true, true).size() <= 48 && BodyWaitLine(false, true).size() <= 48);
    {
        Look l;
        l.want = "heroine";
        PageState s;
        s.headView = true;
        bool live = false;
        for (const std::string& line : Page(l, c, s).lines) live = live || line == BodyWaitLine(true, true);
        Check("bridge: the Head view says when it comes", live);
    }
    // A calm samurai, the Man worn, the Woman chosen.
    bb::In in;
    in.now = 1000;
    in.live = true;
    in.wantHer = true;
    in.wornKnown = true;
    in.wornHer = false;
    in.hero = 0x1000;
    in.at[0] = 100.0f;
    in.at[1] = 200.0f;
    in.at[2] = 300.0f;
    in.yawDeg = 45.0f;
    in.atKnown = true;
    in.play = true;
    in.vrMenu = true;  // the page is still open
    {
        bb::Bridge off;
        bb::In o = in;
        o.live = false;
        Check("bridge: nothing without the word", off.Tick(o).act == bb::Act::None && off.phase() == bb::Phase::Off);
        bb::In same = in;
        same.wantHer = false;
        bb::Out out = off.Tick(same);
        Check("bridge: nothing when the body chosen is worn", out.act == bb::Act::None && off.phase() == bb::Phase::Idle);
    }
    bb::Bridge b;
    bb::Out o = b.Tick(in);
    Check("bridge: the choice noted, waiting", b.phase() == bb::Phase::Waiting && o.act == bb::Act::None &&
                                                   o.line.find("Woman chosen") != std::string::npos);
    in.now += 100;
    o = b.Tick(in);
    Check("bridge: waits while the VR menu is open", o.act == bb::Act::None && o.line.find("VR menu") != std::string::npos);
    in.now += 100;
    Check("bridge: the same reason not said again at once", b.Tick(in).line.empty());
    in.now += bb::kWaitLogMs;
    Check("bridge: said again after a while", !b.Tick(in).line.empty());
    in.vrMenu = false;
    const char* blockers[] = {"fight", "mounted", "down", "game menu", "cutscene", "placing", "saves not watched"};
    for (int k = 0; k < 7; ++k) {
        bb::In x = in;
        x.now += 5000;
        x.fight = k == 0;
        x.mounted = k == 1;
        x.down = k == 2;
        x.gameMenu = k == 3;
        x.play = k != 4;
        x.placing = k == 5;
        x.saveWatched = k != 6;
        bb::Bridge t = b;
        bool waited = true;
        for (int i = 0; i < 40; ++i, x.now += 100) waited = waited && t.Tick(x).act == bb::Act::None;
        Check((std::string("bridge: waits while ") + blockers[k]).c_str(), waited && t.phase() == bb::Phase::Waiting);
    }
    {
        bb::Bridge t = b;
        bb::In x = in;
        x.herReady = false;
        x.herWhy = "her rig was refused in this run";
        x.now += 5000;
        o = t.Tick(x);
        bool waited = o.line.find("her rig was refused") != std::string::npos;
        for (int i = 0; i < 40; ++i, x.now += 100) waited = waited && t.Tick(x).act == bb::Act::None;
        Check("bridge: her body not ready: a wait, never an ask", waited && t.phase() == bb::Phase::Waiting);
        bb::In y = x;
        y.wornKnown = false;  // a new hero whose model is not read yet
        y.now += 100;
        Check("bridge: a model not read yet is a wait", t.Tick(y).act == bb::Act::None && t.phase() == bb::Phase::Waiting);
    }
    in.now += 100;
    o = b.Tick(in);
    Check("bridge: calm starts the count", o.act == bb::Act::None);
    in.now += bb::kCalmMs - 200;
    Check("bridge: not before the calm time", b.Tick(in).act == bb::Act::None);
    in.now += 300;
    in.autoWrites = 7;
    o = b.Tick(in);
    Check("bridge: the autosave asked after the calm", o.act == bb::Act::AskSave && b.phase() == bb::Phase::Saving &&
                                                           o.line.find("SWAP to the Woman") != std::string::npos);
    Check("bridge: the ask went", b.Done(true, "").empty());
    {
        bb::Bridge t = b;
        bb::In x = in;
        x.now += bb::kSaveWaitMs;
        o = t.Tick(x);
        Check("bridge: no auto.sav in time: refused, nothing loaded", o.act == bb::Act::None &&
                                                                         t.phase() == bb::Phase::Stopped &&
                                                                         o.line.find("REFUSED") != std::string::npos);
        x.now += 100;
        Check("bridge: stopped stays stopped", t.Tick(x).act == bb::Act::None && t.phase() == bb::Phase::Stopped);
        x.wantHer = false;
        x.now += 100;
        t.Tick(x);
        x.wantHer = true;
        x.now += 100;
        t.Tick(x);
        Check("bridge: a new click tries again", t.phase() == bb::Phase::Waiting);
    }
    {
        bb::Bridge t = b;
        Check("bridge: a failed ask stops", !t.Done(false, "faulted").empty() && t.phase() == bb::Phase::Stopped);
    }
    in.now += 500;
    Check("bridge: waits for auto.sav", b.Tick(in).act == bb::Act::None && b.phase() == bb::Phase::Saving);
    in.autoWrites = 8;
    in.now += 200;
    b.Tick(in);
    Check("bridge: auto.sav written: the look kept next", b.phase() == bb::Phase::Keeping);
    {
        bb::Bridge t = b;
        bb::In x = in;
        x.now += bb::kKeepWaitMs;
        t.Tick(x);
        Check("bridge: the look not kept in time: refused", t.phase() == bb::Phase::Stopped);
    }
    in.kept = true;
    in.now += 300;
    o = b.Tick(in);
    Check("bridge: the load of auto.sav queued", o.act == bb::Act::QueueLoad && b.phase() == bb::Phase::Loading);
    Check("bridge: the load went", b.Done(true, "").empty());
    // The load: the old hero gone, then a new one, his model read a moment later.
    in.hero = 0;
    in.now += 800;
    Check("bridge: waits through the load", b.Tick(in).act == bb::Act::None && b.phase() == bb::Phase::Loading);
    in.hero = 0x2000;
    in.wornKnown = false;
    in.now += 800;
    Check("bridge: a new hero not read yet", b.Tick(in).act == bb::Act::None && b.phase() == bb::Phase::Loading);
    {
        bb::Bridge t = b;
        bb::In x = in;
        x.wornKnown = true;
        x.wornHer = false;
        x.now += 100;
        o = t.Tick(x);
        Check("bridge: the Man again after the load: refused, one try", t.phase() == bb::Phase::Stopped &&
                                                                         o.line.find("REFUSED after the load") != std::string::npos);
    }
    {
        bb::Bridge t = b;
        bb::In x = in;
        x.now += bb::kLoadWaitMs;
        t.Tick(x);
        Check("bridge: no new hero in time: refused", t.phase() == bb::Phase::Stopped);
    }
    {
        bb::Bridge t = b;
        bb::In x = in;
        x.wornKnown = true;
        x.wornHer = true;
        x.at[0] += 50.0f;  // the save's place: half a metre away
        x.now += 100;
        o = t.Tick(x);
        Check("bridge: swapped, near the spot: kept there", o.act == bb::Act::None && t.phase() == bb::Phase::Idle &&
                                                                o.line.find("SWAPPED") != std::string::npos);
    }
    in.wornKnown = true;
    in.wornHer = true;
    in.at[0] = 900.0f;  // the save's place: 8 m away
    in.now += 100;
    o = b.Tick(in);
    Check("bridge: swapped, then put back where the samurai stood", o.act == bb::Act::PlaceBack &&
                                                                        b.phase() == bb::Phase::Idle &&
                                                                        Near(o.placeAt[0], 100.0f) &&
                                                                        Near(o.placeAt[1], 200.0f) &&
                                                                        Near(o.placeAt[2], 300.0f) &&
                                                                        Near(o.placeYawDeg, 45.0f));
    in.now += 100;
    Check("bridge: nothing more once worn", b.Tick(in).act == bb::Act::None && b.phase() == bb::Phase::Idle);
    // Back to the Man: the same way, no readiness of hers needed.
    in.wantHer = false;
    in.herReady = false;
    in.now += 100;
    b.Tick(in);
    Check("bridge: back to the Man waits too", b.phase() == bb::Phase::Waiting);
    in.now += 100;
    b.Tick(in);
    in.now += bb::kCalmMs;
    Check("bridge: back to the Man asks the autosave", b.Tick(in).act == bb::Act::AskSave);
    in.live = false;
    in.now += 100;
    o = b.Tick(in);
    Check("bridge: the word taken out: off", b.phase() == bb::Phase::Off && !o.line.empty());
}

int main() {
    Meshes();
    Rows();
    Sounds();
    Voice();
    Grunts();
    ClassSounds_();
    ClassBank_();
    Config_();
    Plans();
    SoundValues();
    Pages();
    Saves();
    Previews();
    CurrentArmour();
    Orbits();
    Times();
    Bodies();
    HeroineWiring();
    LogLists();
    Bridges();
    std::printf("samurai_creator_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
