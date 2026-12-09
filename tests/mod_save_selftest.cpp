// Offline checks for the mod's own save folder (src/game/ModSave.h, docs/MOD-SAVE.md):
// save.txt's words, the save root's move (the prefix, case, slashes, the Steam id's folder,
// and paths that are not the save root left alone), the first run's choice, and the copy
// (only .sav files, never over a file that is there, the originals unchanged).
//
//   build\bin\mod_save_selftest.exe

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "game/ModSave.h"

using namespace tsv::modsave;
namespace fs = std::filesystem;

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

void TestParse() {
    Settings s = Parse("");
    Check("parse: no words is the mod's folder, carried", s.where == Where::Mod && s.start == Start::Carry);
    s = Parse("carry\n");
    Check("parse: carry", s.where == Where::Mod && s.start == Start::Carry && s.unknown == 0);
    s = Parse("FRESH\r\n");
    Check("parse: fresh, any case", s.where == Where::Mod && s.start == Start::Fresh);
    s = Parse("mod fresh");
    Check("parse: mod fresh", s.where == Where::Mod && s.start == Start::Fresh);
    s = Parse("mod\n");
    Check("parse: mod alone carries", s.where == Where::Mod && s.start == Start::Carry);
    s = Parse("original\n");
    Check("parse: original", s.where == Where::Original);
    s = Parse("off");
    Check("parse: off is original", s.where == Where::Original);
    s = Parse("# a note\ncarry # the default\n");
    Check("parse: comments", s.where == Where::Mod && s.unknown == 0);
    s = Parse("carry banana\n");
    Check("parse: a word not understood counted", s.unknown == 1 && s.where == Where::Mod);
    for (Choice c : {Choice::Carry, Choice::Fresh, Choice::Original}) {
        Check("parse: each choice's text reads back", ChoiceOf(Parse(ChoiceText(c))) == c);
    }
}

void TestRedirect() {
    const std::wstring docs = L"C:\\Users\\p\\OneDrive\\Documents\\Ghost of Tsushima DIRECTOR'S CUT\\";
    const std::wstring mod = L"D:\\Steam\\steamapps\\common\\Ghost of Tsushima DIRECTOR'S CUT\\TsushimaVR Save\\";
    std::wstring out, player;
    Check("redirect: the player's folder", Redirect(docs + L"76561198003847023\\", docs, mod, &out, &player) &&
                                               out == mod + L"76561198003847023\\" && player == L"76561198003847023");
    Check("redirect: no slash at the end", Redirect(docs + L"76561198003847023", docs, mod, &out) &&
                                               out == mod + L"76561198003847023\\");
    Check("redirect: other case",
          Redirect(L"c:\\users\\P\\onedrive\\DOCUMENTS\\ghost of tsushima director's cut\\76561198003847023\\", docs,
                   mod, &out, &player) &&
              out == mod + L"76561198003847023\\" && player == L"76561198003847023");
    Check("redirect: forward slashes",
          Redirect(L"C:/Users/p/OneDrive/Documents/Ghost of Tsushima DIRECTOR'S CUT/76561198003847023/", docs, mod,
                   &out) &&
              out == mod + L"76561198003847023\\");
    Check("redirect: doubled slashes",
          Redirect(L"C:\\Users\\p\\OneDrive\\Documents\\\\Ghost of Tsushima DIRECTOR'S CUT\\76561198003847023\\", docs,
                   mod, &out) &&
              out == mod + L"76561198003847023\\");
    Check("redirect: the base without its slash", Redirect(docs + L"1\\", docs.substr(0, docs.size() - 1), mod, &out) &&
                                                      out == mod + L"1\\");
    Check("redirect: the mod's base without its slash",
          Redirect(docs + L"1\\", docs, mod.substr(0, mod.size() - 1), &out) && out == mod + L"1\\");
    Check("redirect: an Epic account's folder too", Redirect(docs + L"Epic\\", docs, mod, &out) && out == mod + L"Epic\\");
    // Left alone.
    out = L"untouched";
    Check("redirect: the base itself is not a player's folder", !Redirect(docs, docs, mod, &out) && out == L"untouched");
    Check("redirect: a file in it", !Redirect(docs + L"76561198003847023\\auto.sav", docs, mod, &out));
    Check("redirect: deeper", !Redirect(docs + L"76561198003847023\\x\\", docs, mod, &out));
    Check("redirect: Screenshots' sibling is a folder, not a save path",
          !Redirect(docs + L"Screenshots\\shot.png", docs, mod, &out));
    Check("redirect: the game's fallback without Steam", !Redirect(L"Saves\\", docs, mod, &out));
    Check("redirect: another game's folder",
          !Redirect(L"C:\\Users\\p\\OneDrive\\Documents\\Ghost of Tsushima\\1\\", docs, mod, &out));
    Check("redirect: a longer name that starts the same",
          !Redirect(L"C:\\Users\\p\\OneDrive\\Documents\\Ghost of Tsushima DIRECTOR'S CUT 2\\1\\", docs, mod, &out));
    Check("redirect: the game folder", !Redirect(L"D:\\Steam\\steamapps\\common\\Ghost of Tsushima DIRECTOR'S CUT\\",
                                                 docs, mod, &out));
    Check("redirect: the mod's own folder is not moved again", !Redirect(mod + L"1\\", docs, mod, &out));
    Check("redirect: nothing known", !Redirect(docs + L"1\\", L"", mod, &out) && !Redirect(L"", docs, mod, &out));
    Check("redirect: dots", !Redirect(docs + L"..\\", docs, mod, &out) && !Redirect(docs + L".\\", docs, mod, &out));
}

void TestDecide() {
    const std::vector<std::wstring> none;
    const std::vector<std::wstring> options = {L"user.sav", L"steam_autocloud.vdf"};
    const std::vector<std::wstring> saves = {L"auto.sav", L"backup_00.sav", L"manual_0003.sav", L"user.sav",
                                             L"steam_autocloud.vdf"};
    Check("decide: the mod folder has saves", Decide(saves, saves, Start::Carry) == FirstRun::Existing &&
                                                  Decide(saves, none, Start::Fresh) == FirstRun::Existing);
    Check("decide: empty, carry", Decide(none, saves, Start::Carry) == FirstRun::Carry);
    Check("decide: only the options is empty", Decide(options, saves, Start::Carry) == FirstRun::Carry);
    Check("decide: empty, fresh", Decide(none, saves, Start::Fresh) == FirstRun::Fresh);
    Check("decide: nothing to carry", Decide(none, options, Start::Carry) == FirstRun::Nothing &&
                                          Decide(none, none, Start::Carry) == FirstRun::Nothing);
    Check("decide: a player's own copy counts", Decide({L"auto_old.SAV"}, none, Start::Carry) == FirstRun::Existing);

    auto has = [](const std::vector<std::wstring>& v, const wchar_t* n) {
        for (const auto& s : v) {
            if (s == n) return true;
        }
        return false;
    };
    std::vector<std::wstring> c = ToCopy(saves, none, FirstRun::Carry);
    Check("copy list: carry takes every .sav", c.size() == 4 && has(c, L"auto.sav") && has(c, L"user.sav"));
    Check("copy list: not Steam's file", !has(c, L"steam_autocloud.vdf"));
    c = ToCopy(saves, {L"AUTO.SAV"}, FirstRun::Carry);
    Check("copy list: never one that is there (any case)", c.size() == 3 && !has(c, L"auto.sav"));
    c = ToCopy(saves, none, FirstRun::Fresh);
    Check("copy list: fresh takes the options only", c.size() == 1 && c[0] == L"user.sav");
    c = ToCopy(saves, {L"user.sav"}, FirstRun::Fresh);
    Check("copy list: fresh with the options there", c.empty());
    Check("copy list: nothing when existing", ToCopy(saves, none, FirstRun::Existing).empty());
    Check("copy list: nothing to carry takes the options", ToCopy(options, none, FirstRun::Nothing).size() == 1);
}

void Write(const fs::path& p, const std::string& text) {
    std::ofstream out(p, std::ios::binary);
    out << text;
}

std::string Read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

void TestCopy() {
    const fs::path root = fs::temp_directory_path() / L"tsushimavr_mod_save_selftest";
    std::error_code ec;
    fs::remove_all(root, ec);
    const fs::path original = root / L"docs" / L"76561198003847023";
    fs::create_directories(original);
    Write(original / L"auto.sav", "auto");
    Write(original / L"manual_0001.sav", "manual");
    Write(original / L"user.sav", "options");
    Write(original / L"steam_autocloud.vdf", "steam");
    fs::create_directories(original / L"sub");
    Write(original / L"sub" / L"deep.sav", "deep");
    const auto before = fs::last_write_time(original / L"auto.sav");

    // carry into a folder that is not there yet
    const fs::path mod = root / L"game" / L"TsushimaVR Save" / L"76561198003847023";
    CopyResult r = FirstRunCopy(original.wstring(), mod.wstring(), Start::Carry);
    Check("copy: the folder made", r.folderMade && fs::is_directory(mod));
    Check("copy: carry", r.firstRun == FirstRun::Carry && r.copied == 3 && r.failed == 0);
    Check("copy: the saves are there", Read(mod / L"auto.sav") == "auto" && Read(mod / L"manual_0001.sav") == "manual" &&
                                           Read(mod / L"user.sav") == "options");
    Check("copy: not Steam's file, not a folder", !fs::exists(mod / L"steam_autocloud.vdf") && !fs::exists(mod / L"sub"));
    Check("copy: the originals unchanged", Read(original / L"auto.sav") == "auto" &&
                                               fs::last_write_time(original / L"auto.sav") == before &&
                                               fs::exists(original / L"steam_autocloud.vdf"));

    // the next start: the mod folder has saves, nothing copied, the mod's own kept
    Write(mod / L"auto.sav", "played in VR");
    Write(original / L"manual_0002.sav", "new in the original");
    r = FirstRunCopy(original.wstring(), mod.wstring(), Start::Carry);
    Check("copy: existing", r.firstRun == FirstRun::Existing && r.copied == 0);
    Check("copy: the mod's save never written over", Read(mod / L"auto.sav") == "played in VR");
    Check("copy: nothing new carried once it has saves", !fs::exists(mod / L"manual_0002.sav"));

    // fresh into an empty folder: the options only
    const fs::path fresh = root / L"game2" / L"TsushimaVR Save" / L"76561198003847023";
    r = FirstRunCopy(original.wstring(), fresh.wstring(), Start::Fresh);
    Check("copy: fresh", r.firstRun == FirstRun::Fresh && r.copied == 1 && Read(fresh / L"user.sav") == "options" &&
                             !fs::exists(fresh / L"auto.sav"));
    // and again: the options are there, nothing written
    Write(fresh / L"user.sav", "changed options");
    r = FirstRunCopy(original.wstring(), fresh.wstring(), Start::Fresh);
    Check("copy: fresh again writes nothing", r.copied == 0 && Read(fresh / L"user.sav") == "changed options");
    // carry chosen later while it is still empty of saves: the saves come, the options stay
    r = FirstRunCopy(original.wstring(), fresh.wstring(), Start::Carry);
    Check("copy: carry later", r.firstRun == FirstRun::Carry && r.copied == 3 &&
                                   Read(fresh / L"user.sav") == "changed options" && Read(fresh / L"auto.sav") == "auto");

    // no original folder (a new player): nothing to carry, the folder made
    const fs::path nobody = root / L"game3" / L"TsushimaVR Save" / L"1";
    r = FirstRunCopy((root / L"docs" / L"1").wstring(), nobody.wstring(), Start::Carry);
    Check("copy: nothing to carry", r.folderMade && r.firstRun == FirstRun::Nothing && r.copied == 0 &&
                                        fs::is_directory(nobody));

    // a mod folder that cannot be made (a file in its place)
    Write(root / L"blocked", "a file");
    r = FirstRunCopy(original.wstring(), (root / L"blocked" / L"1").wstring(), Start::Carry);
    Check("copy: a folder that cannot be made", !r.folderMade && r.copied == 0);

    fs::remove_all(root, ec);
}

}  // namespace

int main() {
    TestParse();
    TestRedirect();
    TestDecide();
    TestCopy();
    std::printf("mod_save_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
