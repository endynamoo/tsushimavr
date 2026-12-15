#pragma once

// The launcher's installer and update check: TsushimaVR.exe can run from anywhere (from
// Downloads, say), find the game, and install or update the mod there from the latest
// release on GitHub. docs/LAUNCHER-DESIGN.md ("Install and update") has the plan.
//
// Why release zips and not a `git clone`: a player has no git and no compiler, and the
// clone is source code. A release zip is the built, self-tested artefact, with a manifest
// that names every file's SHA-256, and GitHub's API gives the zip's own SHA-256 ("digest").
//
// Rules this file keeps (installer_selftest checks each):
// - The only source is this repository's releases: the API on api.github.com, and the
//   download URL is made here from the tag and the asset's name (never taken from the
//   answer), and only github.com's own hosts may answer it.
// - Nothing is written before the zip's SHA-256 matches the release, and every file in it
//   matches the manifest inside it (and nothing else is in it).
// - Files go to a staging folder first, then the old ones are moved into a dated backup
//   folder (TsushimaVR\backup-<date>), then the new ones are moved in. Any failure puts
//   everything back.
// - Only files that are the mod's are touched: those in the new or the old manifest, and
//   the known names of older releases and development builds. Never the game's own files,
//   never the player's settings, and never a d3d12.dll or dinput8.dll that is not the
//   pinned ASI loader (by SHA-256): those are left, with a warning.
// - Never a downgrade, never without the player pressing the button.
//
// No Windows code here: the network, the files and the log are behind small interfaces, so
// the tests run offline with fixtures (src/launcher/InstallerWin.h has the real ones).

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "launcher/Archive.h"
#include "launcher/Json.h"

namespace tsv::installer {

// --- Where releases come from ------------------------------------------------------------

inline constexpr const char* kApiHost = "api.github.com";
inline constexpr const char* kDownloadHost = "github.com";
inline constexpr const char* kRepoPath = "/repos/endynamoo/tsushimavr";
inline constexpr const char* kReleasesPage = "https://github.com/endynamoo/tsushimavr/releases";
// While in alpha every release is a pre-release, so the check includes them.
inline constexpr bool kIncludePrereleases = true;

// Ultimate ASI Loader v10.0.4 (tools/dev_release.ps1 pins it): the only d3d12.dll or
// dinput8.dll the installer replaces or sets aside.
inline constexpr const char* kLoaderSha256 = "aefcb1f8f74bf998c3f0ccf1576174da31bdb07ee37fb332aca184842bb97ffb";

inline constexpr size_t kMaxApiAnswer = 4u << 20;
inline constexpr size_t kMaxZip = 64u << 20;

inline constexpr const wchar_t* kModFolder = L"TsushimaVR\\";
inline constexpr const wchar_t* kManifestPath = L"TsushimaVR\\manifest.txt";
inline constexpr const wchar_t* kInstalledPath = L"TsushimaVR\\installed.txt";  // written by the installer
inline constexpr const wchar_t* kStagingDir = L"TsushimaVR\\update\\";
inline constexpr const wchar_t* kBackupPrefix = L"backup-";
inline constexpr int kBackupsKept = 2;

inline std::string Narrow(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s += c < 0x80 ? static_cast<char>(c) : '?';
    return s;
}

inline std::wstring WidenAscii(const std::string& s) {
    std::wstring w;
    for (char c : s) w += static_cast<unsigned char>(c) < 0x80 ? static_cast<wchar_t>(c) : L'?';
    return w;
}

inline std::wstring LowerW(std::wstring s) {
    for (wchar_t& c : s) c = (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c;
    return s;
}

// --- Names and paths -------------------------------------------------------------------------

// A tag or an asset name that may go into a URL path: letters, digits, '.', '-', '_'.
inline bool SafeName(const std::string& s, size_t maxLength = 100) {
    if (s.empty() || s.size() > maxLength || s == "." || s == "..") return false;
    for (char c : s) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
                        c == '-' || c == '_';
        if (!ok) return false;
    }
    return true;
}

// A path from a zip or a manifest, as a relative Windows path (backslashes), or empty when it
// could leave the game folder or is not a plain name: no "..", no drive, no leading slash,
// no device names, only letters, digits, space, '.', '-', '_', at most three deep, and only
// in the game folder itself, TsushimaVR\ or assets\.
inline std::wstring SafeRelative(const std::string& path) {
    if (path.empty() || path.size() > 200) return {};
    std::vector<std::string> parts;
    std::string part;
    for (size_t i = 0; i <= path.size(); ++i) {
        const char c = i < path.size() ? path[i] : '/';
        if (c == '/' || c == '\\') {
            if (part.empty() || part == "." || part == "..") return {};
            if (part.back() == '.' || part.back() == ' ' || part.front() == ' ') return {};
            parts.push_back(part);
            part.clear();
            continue;
        }
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
                        c == '-' || c == '_' || c == ' ';
        if (!ok) return {};
        part += c;
    }
    if (parts.empty() || parts.size() > 3) return {};
    for (const std::string& p : parts) {
        std::string base = p.substr(0, p.find('.'));
        for (char& c : base) c = static_cast<char>(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c);
        static const char* const kDevices[] = {"CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4",
                                               "COM5", "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2", "LPT3",
                                               "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};
        for (const char* d : kDevices) {
            if (base == d) return {};
        }
    }
    if (parts.size() > 1) {
        std::string top = parts.front();
        for (char& c : top) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        if (top != "tsushimavr" && top != "assets") return {};
    }
    std::wstring out;
    for (size_t i = 0; i < parts.size(); ++i) out += (i ? L"\\" : L"") + WidenAscii(parts[i]);
    return out;
}

// The game's own files: never written, moved or removed, whatever a list says.
inline bool GameFile(const std::wstring& relative) {
    const std::wstring p = LowerW(relative);
    static const wchar_t* const kGame[] = {L"ghostoftsushima.exe", L"steam_api64.dll",
                                           L"amd_ags_x64.dll", L"sl.interposer.dll", L"nvngx_dlss.dll"};
    for (const wchar_t* g : kGame) {
        if (p == g) return true;
    }
    // The game's data and its own folders.
    return p.rfind(L"cache", 0) == 0 || p.rfind(L"psarc", 0) == 0 || (p.size() > 6 && p.substr(p.size() - 6) == L".psarc");
}

// Whether a URL's host may answer: only GitHub's own (the API, the download page, and where
// GitHub sends a release asset).
inline bool HostAllowed(const std::string& host) {
    std::string h;
    for (char c : host) h += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    return h == "api.github.com" || h == "github.com" || h == "objects.githubusercontent.com" ||
           h == "release-assets.githubusercontent.com";
}

// "https://host/..." -> host, or empty when it is not https.
inline std::string HttpsHost(const std::string& url) {
    const std::string scheme = "https://";
    if (url.compare(0, scheme.size(), scheme) != 0) return {};
    const size_t end = url.find_first_of("/:?#", scheme.size());
    return url.substr(scheme.size(), end == std::string::npos ? std::string::npos : end - scheme.size());
}

// --- Versions ---------------------------------------------------------------------------------

struct Version {
    bool ok = false;
    int major = 0, minor = 0, patch = 0;
    std::string pre;  // "alpha-rc1", or empty for a final release
};

// "v0.1.0-alpha-rc1" (the leading v and a "+build" end are optional and ignored).
inline Version ParseVersion(const std::string& tag) {
    Version v;
    size_t at = (!tag.empty() && (tag[0] == 'v' || tag[0] == 'V')) ? 1 : 0;
    int* parts[3] = {&v.major, &v.minor, &v.patch};
    for (int i = 0; i < 3; ++i) {
        if (at >= tag.size() || tag[at] < '0' || tag[at] > '9') return {};
        int n = 0, digits = 0;
        while (at < tag.size() && tag[at] >= '0' && tag[at] <= '9') {
            n = n * 10 + (tag[at++] - '0');
            if (++digits > 6) return {};
        }
        *parts[i] = n;
        if (i < 2) {
            if (at >= tag.size() || tag[at] != '.') return {};
            ++at;
        }
    }
    if (at < tag.size() && tag[at] == '-') {
        const size_t plus = tag.find('+', at);
        v.pre = tag.substr(at + 1, plus == std::string::npos ? std::string::npos : plus - at - 1);
        if (v.pre.empty()) return {};
        at = plus == std::string::npos ? tag.size() : plus;
    }
    if (at < tag.size() && tag[at] != '+') return {};
    v.ok = true;
    return v;
}

namespace detail {
// "alpha-rc10" -> alpha, rc, 10: runs of letters and of digits; '.', '-' and '_' only split.
inline std::vector<std::string> Tokens(const std::string& pre) {
    std::vector<std::string> out;
    std::string cur;
    int kind = 0;  // 1 letters, 2 digits
    for (char c : pre) {
        const int k = (c >= '0' && c <= '9') ? 2 : (c == '.' || c == '-' || c == '_') ? 0 : 1;
        if (k != kind && !cur.empty()) {
            out.push_back(cur);
            cur.clear();
        }
        kind = k;
        if (k) cur += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}
inline bool Digits(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}
}  // namespace detail

// -1, 0 or 1. A final release is after its pre-releases; pre-releases compare by their
// parts (numbers as numbers), and a release candidate ("-alpha-rc1") is before what it is
// the candidate for ("-alpha").
inline int CompareVersions(const Version& a, const Version& b) {
    const int ax[3] = {a.major, a.minor, a.patch};
    const int bx[3] = {b.major, b.minor, b.patch};
    for (int i = 0; i < 3; ++i) {
        if (ax[i] != bx[i]) return ax[i] < bx[i] ? -1 : 1;
    }
    if (a.pre.empty() || b.pre.empty()) {
        if (a.pre.empty() && b.pre.empty()) return 0;
        return a.pre.empty() ? 1 : -1;
    }
    const auto ta = detail::Tokens(a.pre), tb = detail::Tokens(b.pre);
    for (size_t i = 0; i < std::min(ta.size(), tb.size()); ++i) {
        const std::string &x = ta[i], &y = tb[i];
        if (x == y) continue;
        const bool nx = detail::Digits(x), ny = detail::Digits(y);
        if (nx && ny) {
            const std::string xs = x.substr(std::min(x.find_first_not_of('0'), x.size() - 1));
            const std::string ys = y.substr(std::min(y.find_first_not_of('0'), y.size() - 1));
            if (xs.size() != ys.size()) return xs.size() < ys.size() ? -1 : 1;
            return xs < ys ? -1 : 1;
        }
        if (nx != ny) return nx ? -1 : 1;
        return x < y ? -1 : 1;
    }
    if (ta.size() == tb.size()) return 0;
    // One goes on: "rc" after the common part makes it a candidate, so it comes first.
    const bool aLonger = ta.size() > tb.size();
    const std::string& next = aLonger ? ta[tb.size()] : tb[ta.size()];
    const bool candidate = next == "rc" || next == "pre";
    return (aLonger != candidate) ? 1 : -1;
}

inline int CompareTags(const std::string& a, const std::string& b) {
    return CompareVersions(ParseVersion(a), ParseVersion(b));
}

// --- Releases (the GitHub API's answer) --------------------------------------------------------

struct Asset {
    std::string name;
    long long size = -1;
    std::string sha256;  // from "digest": "sha256:<hex>", or empty
};

struct Release {
    std::string tag;
    std::string name;
    bool prerelease = false;
    bool draft = false;
    Asset zip;  // the TsushimaVR-*.zip, if it has one
    bool hasZip = false;
};

inline bool IsHex64(const std::string& s) {
    if (s.size() != 64) return false;
    for (char c : s) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

// "sha256:<64 lowercase hex>" -> the hex, or empty.
inline std::string DigestSha256(const std::string& digest) {
    const std::string prefix = "sha256:";
    if (digest.compare(0, prefix.size(), prefix) != 0) return {};
    std::string hex = digest.substr(prefix.size());
    for (char& c : hex) c = static_cast<char>(c >= 'A' && c <= 'F' ? c - 'A' + 'a' : c);
    return IsHex64(hex) ? hex : std::string{};
}

inline bool ReleaseZipName(const std::string& name) {
    return SafeName(name) && name.size() > 15 && name.compare(0, 11, "TsushimaVR-") == 0 &&
           name.compare(name.size() - 4, 4, ".zip") == 0;
}

// The releases in /releases (an array) or /releases/latest (one object). Releases without a
// tag that can go into a URL are left out.
inline std::vector<Release> ParseReleases(const std::string& text, std::string* error) {
    std::vector<Release> out;
    json::Value root;
    if (!json::Parse(text, &root, error)) return out;
    std::vector<const json::Value*> list;
    if (root.IsArray()) {
        for (const json::Value& v : root.items) list.push_back(&v);
    } else if (root.IsObject()) {
        list.push_back(&root);
    } else {
        *error = "the answer is not a list of releases";
        return out;
    }
    for (const json::Value* r : list) {
        if (!r->IsObject()) continue;
        Release rel;
        rel.tag = r->operator[]("tag_name").text;
        rel.name = r->operator[]("name").text;
        rel.prerelease = r->operator[]("prerelease").IsTrue();
        rel.draft = r->operator[]("draft").IsTrue();
        if (!SafeName(rel.tag, 64)) continue;
        for (const json::Value& a : r->operator[]("assets").items) {
            const std::string name = a["name"].text;
            if (!ReleaseZipName(name)) continue;
            rel.zip.name = name;
            rel.zip.size = a["size"].Integer();
            rel.zip.sha256 = DigestSha256(a["digest"].text);
            rel.hasZip = true;
            break;
        }
        out.push_back(rel);
    }
    return out;
}

// The newest release that can be installed: not a draft, a version tag, a zip with its
// SHA-256 and a sane size; pre-releases only when asked.
inline const Release* PickLatest(const std::vector<Release>& releases, bool includePre) {
    const Release* best = nullptr;
    for (const Release& r : releases) {
        if (r.draft || (r.prerelease && !includePre) || !r.hasZip || r.zip.sha256.empty()) continue;
        if (r.zip.size <= 0 || r.zip.size > static_cast<long long>(kMaxZip)) continue;
        if (!ParseVersion(r.tag).ok) continue;
        if (!best || CompareTags(r.tag, best->tag) > 0) best = &r;
    }
    return best;
}

inline std::string ReleasesPath() { return std::string(kRepoPath) + "/releases?per_page=30"; }

// Made here from the tag and the name, never taken from the answer.
inline std::string DownloadPath(const Release& r) {
    return "/endynamoo/tsushimavr/releases/download/" + r.tag + "/" + r.zip.name;
}

// With "Accept: application/vnd.github.sha", the 40-character commit of a tag.
inline std::string CommitPath(const std::string& tag) { return std::string(kRepoPath) + "/commits/" + tag; }

// --- The manifest inside a release ------------------------------------------------------------

struct ManifestFile {
    std::string sha256;
    std::wstring path;  // SafeRelative
};

struct Manifest {
    bool ok = false;
    std::string commit;
    std::string tag;  // "tag: ..." (releases made with dev_release.ps1 -Tag), or empty
    std::vector<ManifestFile> files;
    std::string error;
};

// tools/dev_release.ps1's manifest.txt: "commit: <sha>", maybe "tag: <tag>", then after
// "files (sha256):" one "<hex>  <path>" a line. A BOM and CR LF are fine.
inline Manifest ParseManifest(const std::string& text) {
    Manifest m;
    size_t start = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    bool inFiles = false;
    std::set<std::wstring> seen;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty()) continue;
        if (!inFiles) {
            if (line.rfind("commit: ", 0) == 0) {
                const std::string c = line.substr(8);
                if (c.size() == 40 && std::all_of(c.begin(), c.end(), [](char x) {
                        return (x >= '0' && x <= '9') || (x >= 'a' && x <= 'f');
                    })) {
                    m.commit = c;
                }
            } else if (line.rfind("tag: ", 0) == 0) {
                const std::string t = line.substr(5);
                if (SafeName(t, 64)) m.tag = t;
            } else if (line == "files (sha256):") {
                inFiles = true;
            }
            continue;
        }
        if (line.size() < 67 || line.compare(64, 2, "  ") != 0) {
            m.error = "a bad line in the manifest's file list";
            return m;
        }
        ManifestFile f;
        f.sha256 = line.substr(0, 64);
        if (!IsHex64(f.sha256)) {
            m.error = "a bad hash in the manifest";
            return m;
        }
        f.path = SafeRelative(line.substr(66));
        if (f.path.empty() || GameFile(f.path)) {
            m.error = "a path in the manifest that is not allowed: " + line.substr(66);
            return m;
        }
        if (!seen.insert(LowerW(f.path)).second) {
            m.error = "a file twice in the manifest";
            return m;
        }
        m.files.push_back(f);
    }
    if (m.commit.empty()) {
        m.error = "the manifest has no commit";
    } else if (m.files.empty()) {
        m.error = "the manifest lists no files";
    } else {
        m.ok = true;
    }
    return m;
}

// TsushimaVR\installed.txt: what the installer put in, so that the update check knows the
// tag of a release whose manifest has none.
struct Installed {
    std::string tag, commit, asset;
};

inline std::string InstalledText(const Installed& i, const std::string& when) {
    return "# TsushimaVR: installed by the launcher. The update check reads this.\n"
           "tag: " + i.tag + "\ncommit: " + i.commit + "\nasset: " + i.asset + "\ninstalled: " + when + "\n";
}

inline Installed ParseInstalled(const std::string& text) {
    Installed i;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        while (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("tag: ", 0) == 0 && SafeName(line.substr(5), 64)) i.tag = line.substr(5);
        if (line.rfind("commit: ", 0) == 0) i.commit = line.substr(8);
        if (line.rfind("asset: ", 0) == 0) i.asset = line.substr(7);
    }
    return i;
}

// --- What is in the game folder now, and what to offer -------------------------------------------

struct Local {
    bool mod = false;       // tsushimavr.asi
    bool manifest = false;  // TsushimaVR\manifest.txt with a commit: a release
    std::string tag;        // the release's tag, when known
    std::string commit;
};

// From the folder's files: the manifest, and installed.txt when it is about the same commit.
inline Local ReadLocal(bool mod, const std::string& manifestText, const std::string& installedText) {
    Local l;
    l.mod = mod;
    const Manifest m = ParseManifest(manifestText);
    if (!m.commit.empty()) {
        l.manifest = true;
        l.commit = m.commit;
        l.tag = m.tag;
        const Installed i = ParseInstalled(installedText);
        if (l.tag.empty() && i.commit == m.commit) l.tag = i.tag;
    }
    return l;
}

enum class UpdateState {
    Off,           // no game folder: no check
    Checking,
    Failed,        // the check could not be made (offline, GitHub's limit)
    NoRelease,     // nothing on GitHub that can be installed
    NotInstalled,  // offer Install
    DevBuild,      // the mod without a release manifest: a development build
    UpToDate,
    Available,     // a newer release: offer Update
    Newer,         // the installed one is newer than the latest release: nothing (never a downgrade)
    Unknown,       // a release build that is not one of the releases: offer Install, said plainly
};

inline UpdateState Decide(const Local& local, const Release* latest, const std::string& latestCommit) {
    if (!latest) return UpdateState::NoRelease;
    if (!local.mod && !local.manifest) return UpdateState::NotInstalled;
    if (!local.manifest) return UpdateState::DevBuild;
    if (ParseVersion(local.tag).ok) {
        const int c = CompareTags(latest->tag, local.tag);
        return c > 0 ? UpdateState::Available : c == 0 ? UpdateState::UpToDate : UpdateState::Newer;
    }
    if (!local.commit.empty() && local.commit == latestCommit) return UpdateState::UpToDate;
    return UpdateState::Unknown;
}

// The button next to the line, or none. A development build gets one only for players: a
// developer (launcher_dev.txt) keeps the folder as it is.
inline const wchar_t* OfferLabel(UpdateState s, bool dev) {
    switch (s) {
        case UpdateState::NotInstalled: return L"Install";
        case UpdateState::Available: return L"Update";
        case UpdateState::Unknown: return L"Install";
        case UpdateState::DevBuild: return dev ? L"" : L"Install";
        default: return L"";
    }
}

inline std::wstring UpdateLine(UpdateState s, const Local& local, const std::string& latestTag,
                               const std::string& error) {
    const std::wstring latest = WidenAscii(latestTag);
    const std::wstring have = !local.tag.empty() ? WidenAscii(local.tag)
                              : local.commit.size() >= 7 ? L"commit " + WidenAscii(local.commit.substr(0, 7))
                                                         : std::wstring(L"unknown");
    switch (s) {
        case UpdateState::Checking: return L"Checking...";
        case UpdateState::Failed: return L"Check failed";
        case UpdateState::NoRelease: return L"No release found";
        case UpdateState::NotInstalled: return L"Not installed, " + latest + L" ready";
        case UpdateState::DevBuild: return L"Dev build, latest " + latest;
        case UpdateState::UpToDate: return L"Up to date, " + have;
        case UpdateState::Available: return L"Update " + latest + L", you have " + have;
        case UpdateState::Newer: return L"Newer than " + latest;
        case UpdateState::Unknown: return L"Not a release, latest " + latest;
        default: return {};
    }
}

// --- Auto update (the home screen's tick) ----------------------------------------------------------
//
// A tick that alpha testers turn on: a newer release is downloaded, checked and installed
// without a question, and the launcher starts again as the new version. It uses the same
// check as the Update button (kIncludePrereleases: one setting, so alpha pre-releases count),
// the same download checks and the same installer, plus Request::onlyNewer.

// The launcher's tsushimavr_launcher.ini line. Off unless the line says 1.
inline constexpr const char* kAutoUpdateKey = "auto_update";
inline std::string AutoUpdateLine(bool on) { return std::string(kAutoUpdateKey) + "=" + (on ? "1" : "0") + "\n"; }
// True if `line` is the auto update line; `on` is then its value.
inline bool AutoUpdateFromLine(std::string line, bool* on) {
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
    const std::string key = std::string(kAutoUpdateKey) + "=";
    if (line.compare(0, key.size(), key) != 0) return false;
    *on = line.substr(key.size()) == "1";
    return true;
}

enum class AutoWhy {
    Install,      // go
    Off,          // the tick is off
    NoUpdate,     // nothing newer (or not a release install: Install stays the player's button)
    DevFolder,    // launcher_dev.txt: a developer's folder is never changed by itself
    GameRunning,
    Counting,     // Skip launcher is counting down
    Busy,         // an install is running, or this release was already tried in this run
    NeedsAdmin,   // the folder needs administrator rights: only from the player's button
};

struct AutoInput {
    bool ticked = false;
    UpdateState state = UpdateState::Off;
    bool dev = false;
    bool gameRunning = false;
    bool counting = false;
    bool installing = false;
    bool triedThisTag = false;
    bool writable = true;
};

inline AutoWhy DecideAuto(const AutoInput& in) {
    if (!in.ticked) return AutoWhy::Off;
    if (in.state != UpdateState::Available) return AutoWhy::NoUpdate;
    if (in.dev) return AutoWhy::DevFolder;
    if (in.installing || in.triedThisTag) return AutoWhy::Busy;
    if (in.counting) return AutoWhy::Counting;
    if (in.gameRunning) return AutoWhy::GameRunning;
    if (!in.writable) return AutoWhy::NeedsAdmin;
    return AutoWhy::Install;
}

// The line shown when the tick is on and the update waits (empty: nothing to say).
inline std::wstring AutoNote(AutoWhy why, const std::string& tag) {
    const std::wstring t = WidenAscii(tag);
    switch (why) {
        case AutoWhy::DevFolder: return L"Update " + t + L": a dev setup is never updated by itself";
        case AutoWhy::GameRunning: return L"Update " + t + L" waits: the game is running";
        case AutoWhy::NeedsAdmin: return L"Update " + t + L": needs administrator rights, press Update";
        default: return {};
    }
}

// Empty if `releaseTag` may replace `installedTag`; otherwise why not. Never a downgrade or
// the same version again, and never over a version that is not known.
inline std::string NotNewerError(const std::string& installedTag, const std::string& releaseTag) {
    if (!ParseVersion(releaseTag).ok) return "the release's tag is not a version: " + releaseTag;
    if (!ParseVersion(installedTag).ok) return "the installed version is not known, so the update cannot be checked as newer";
    if (CompareTags(releaseTag, installedTag) <= 0) {
        return releaseTag + " is not newer than the installed " + installedTag + " (no downgrade)";
    }
    return {};
}

// The launcher's own update: the installer moves the running TsushimaVR.exe aside into the
// dated backup (Windows allows renaming a running exe) after every file matched the
// manifest, and puts the release's in. Leftovers of a self-update by another way (.old /
// .new next to the exe) are removed on start.
inline std::vector<std::wstring> SelfUpdateLeftovers(const std::wstring& exeDir) {
    return {exeDir + L"TsushimaVR.exe.old", exeDir + L"TsushimaVR.exe.new"};
}
inline constexpr const wchar_t* kUpdatedArg = L"--updated";
// The tag after --updated, if it is a version tag; otherwise empty.
inline std::string UpdatedTag(const std::vector<std::wstring>& args) {
    for (size_t i = 0; i + 1 < args.size(); ++i) {
        if (args[i] != kUpdatedArg) continue;
        const std::wstring& w = args[i + 1];
        if (w.size() > 64 || !std::all_of(w.begin(), w.end(), [](wchar_t c) { return c > 32 && c < 127; })) return {};
        std::string tag;
        for (wchar_t c : w) tag += static_cast<char>(c);
        return SafeName(tag, 64) && ParseVersion(tag).ok ? tag : std::string{};
    }
    return {};
}

// The SHA-256 a manifest gives a path, or empty.
inline std::string ManifestSha(const Manifest& m, const std::wstring& path) {
    for (const ManifestFile& f : m.files) {
        if (LowerW(f.path) == LowerW(path)) return f.sha256;
    }
    return {};
}

// --- The dependency check before an install --------------------------------------------------------

enum class DepLevel { Ok, Warn, Block };

struct DepItem {
    DepLevel level = DepLevel::Ok;
    std::wstring text;
};

struct Deps {
    unsigned windowsMajor = 0, windowsBuild = 0;
    bool gpu = false;
    std::wstring gpuName;
    bool gameFound = false;
    int build = 0;  // 0 checking, 1 the supported one, 2 another, 3 could not be read
    std::wstring buildLabel;
    bool gameRunning = false;
    bool vigem = false;
    size_t runtimes = 0;
    bool writable = true;  // false: Windows asks for administrator rights for the copy
    unsigned long long freeBytes = 0;
    unsigned long long neededBytes = 0;
};

// Bytes the install needs in the game folder's drive: the staged files, room for the
// backup, and a margin.
inline unsigned long long NeededBytes(long long zipSize) {
    const unsigned long long zip = zipSize > 0 ? static_cast<unsigned long long>(zipSize) : (8ull << 20);
    return zip * 6 + (64ull << 20);
}

inline std::vector<DepItem> DependencyCheck(const Deps& d) {
    std::vector<DepItem> items;
    const auto add = [&](DepLevel level, std::wstring text) { items.push_back({level, std::move(text)}); };
    if (d.windowsMajor < 10) {
        add(DepLevel::Block, L"Windows 10 or 11 is needed (the game needs it too).");
    } else {
        add(DepLevel::Ok, L"Windows " + std::to_wstring(d.windowsMajor) + L" (build " + std::to_wstring(d.windowsBuild) + L")");
    }
    if (!d.gameFound) {
        add(DepLevel::Block, L"The game was not found: choose its folder with Browse.");
        return items;
    }
    if (d.gameRunning) add(DepLevel::Block, L"The game is running: close it first.");
    switch (d.build) {
        case 1: add(DepLevel::Ok, L"Game version " + d.buildLabel + L": supported."); break;
        case 2:
            add(DepLevel::Warn, L"The game is not version " + d.buildLabel +
                                    L": the mod stays off until it supports this version (update the game in Steam)."); break;
        case 3: add(DepLevel::Warn, L"The game's version could not be read."); break;
        default: add(DepLevel::Warn, L"The game's version is still being checked."); break;
    }
    add(d.gpu ? DepLevel::Ok : DepLevel::Warn, d.gpu ? L"Graphics card: " + d.gpuName : L"No graphics card was found.");
    // ViGEmBus is no longer needed (2026-12-15): the VR controllers go into the game's own pad.
    add(DepLevel::Ok, d.vigem ? L"ViGEmBus is installed (not needed any more: the mod uses the game's own pad)."
                              : L"No gamepad driver needed: the mod uses the game's own pad.");
    add(d.runtimes ? DepLevel::Ok : DepLevel::Warn,
        d.runtimes ? L"An OpenXR runtime is installed." : L"No OpenXR runtime: install your headset's PC software before playing in VR.");
    if (!d.writable) {
        add(DepLevel::Warn, L"The game folder needs administrator rights to change: Windows will ask, for the copy only.");
    } else {
        add(DepLevel::Ok, L"The game folder can be written.");
    }
    if (d.freeBytes < d.neededBytes) {
        add(DepLevel::Block, L"Not enough free disk space: " + std::to_wstring(d.neededBytes >> 20) + L" MB are needed, " +
                                 std::to_wstring(d.freeBytes >> 20) + L" MB are free.");
    } else {
        add(DepLevel::Ok, L"Free disk space: " + std::to_wstring(d.freeBytes >> 20) + L" MB.");
    }
    return items;
}

inline bool DepsBlock(const std::vector<DepItem>& items) {
    for (const DepItem& i : items) {
        if (i.level == DepLevel::Block) return true;
    }
    return false;
}

// --- Interfaces: network, files, log ------------------------------------------------------------------

struct Log {
    virtual ~Log() = default;
    virtual void Line(const std::string& text) = 0;
};

struct Http {
    virtual ~Http() = default;
    // GET https://host/path. False (with `error`) on any failure, a status other than 200,
    // an answer over `limit` bytes, or a redirect to a host that HostAllowed refuses.
    // `progress` (may be null) is called with the bytes so far and the total (0 if unknown).
    virtual bool Get(const std::string& host, const std::string& path, const std::string& accept, size_t limit,
                     std::string* body, std::string* error,
                     void (*progress)(void* context, size_t done, size_t total) = nullptr,
                     void* context = nullptr) = 0;
};

// Full paths. Move never replaces a file that is there.
struct Files {
    virtual ~Files() = default;
    virtual bool Exists(const std::wstring& path) = 0;
    virtual bool Read(const std::wstring& path, std::string* data) = 0;
    virtual bool Write(const std::wstring& path, const std::string& data) = 0;
    virtual bool MakeDirs(const std::wstring& dir) = 0;
    virtual bool Move(const std::wstring& from, const std::wstring& to) = 0;
    virtual bool Remove(const std::wstring& path) = 0;
    virtual bool RemoveTree(const std::wstring& dir) = 0;  // true if it is gone (or was never there)
    virtual std::vector<std::wstring> Folders(const std::wstring& dir) = 0;  // names of the folders in it
};

inline std::wstring ParentOf(const std::wstring& path) {
    const size_t slash = path.find_last_of(L'\\');
    return slash == std::wstring::npos ? std::wstring{} : path.substr(0, slash + 1);
}

// --- The update check ---------------------------------------------------------------------------------

struct CheckResult {
    bool ok = false;
    std::string error;
    bool hasLatest = false;
    Release latest;
    std::string latestCommit;  // only looked up for a release build without a tag
    UpdateState state = UpdateState::Failed;
};

inline CheckResult CheckForUpdate(Http& http, Log& log, const Local& local) {
    CheckResult r;
    std::string body, error;
    log.Line("update check: GET https://" + std::string(kApiHost) + ReleasesPath());
    if (!http.Get(kApiHost, ReleasesPath(), "application/vnd.github+json", kMaxApiAnswer, &body, &error)) {
        r.error = error;
        log.Line("update check failed: " + error);
        return r;
    }
    const std::vector<Release> releases = ParseReleases(body, &error);
    if (!error.empty()) {
        r.error = "GitHub's answer could not be read (" + error + ")";
        log.Line("update check failed: " + r.error);
        return r;
    }
    r.ok = true;
    const Release* latest = PickLatest(releases, kIncludePrereleases);
    if (latest) {
        r.hasLatest = true;
        r.latest = *latest;
        if (local.manifest && !ParseVersion(local.tag).ok && !local.commit.empty()) {
            std::string sha;
            if (http.Get(kApiHost, CommitPath(latest->tag), "application/vnd.github.sha", 1024, &sha, &error)) {
                while (!sha.empty() && (sha.back() == '\n' || sha.back() == '\r' || sha.back() == ' ')) sha.pop_back();
                if (sha.size() == 40) r.latestCommit = sha;
            } else {
                log.Line("update check: the commit of " + latest->tag + " could not be read: " + error);
            }
        }
    }
    r.state = Decide(local, latest ? &r.latest : nullptr, r.latestCommit);
    log.Line("update check: " + std::to_string(releases.size()) + " releases, latest " +
             (latest ? latest->tag + " (" + latest->zip.name + ", " + std::to_string(latest->zip.size) + " bytes)"
                     : std::string("none")) +
             "; installed " + (local.manifest ? (local.tag.empty() ? "commit " + local.commit : local.tag)
                                              : local.mod ? std::string("development build") : std::string("nothing")) +
             "; state " + std::to_string(static_cast<int>(r.state)));
    return r;
}

// Downloads the release's zip and checks its size and SHA-256 against what the API said.
inline bool DownloadRelease(Http& http, Log& log, const Release& release, std::string* zip, std::string* error,
                            void (*progress)(void*, size_t, size_t) = nullptr, void* context = nullptr) {
    zip->clear();
    if (!release.hasZip || !ReleaseZipName(release.zip.name) || !SafeName(release.tag, 64) ||
        release.zip.sha256.empty()) {
        *error = "the release has no zip with a SHA-256";
        return false;
    }
    log.Line("download: GET https://" + std::string(kDownloadHost) + DownloadPath(release));
    if (!http.Get(kDownloadHost, DownloadPath(release), "application/octet-stream", kMaxZip, zip, error, progress,
                  context)) {
        log.Line("download failed: " + *error);
        return false;
    }
    if (release.zip.size > 0 && static_cast<long long>(zip->size()) != release.zip.size) {
        *error = "the download is " + std::to_string(zip->size()) + " bytes, not " + std::to_string(release.zip.size);
        log.Line("download failed: " + *error);
        return false;
    }
    const std::string sha = archive::Sha256Hex(*zip);
    if (sha != release.zip.sha256) {
        *error = "the download's SHA-256 is not the release's";
        log.Line("download failed: sha256 " + sha + ", the release says " + release.zip.sha256);
        return false;
    }
    log.Line("download: " + std::to_string(zip->size()) + " bytes, sha256 " + sha + " matches the release");
    return true;
}

// --- The install ---------------------------------------------------------------------------------------

// Names from earlier releases and development builds that are the mod's and no longer
// shipped (tools/uninstall.ps1 removes them too). The launcher adds the development switch
// files (LauncherCore.h DevSwitches) to these.
inline const std::vector<std::wstring>& KnownOldFiles() {
    static const std::vector<std::wstring> files = {
        L"jin_body.obj", L"tsushimavr_cbv.bin", L"pose_trace.bin", L"TsushimaVR-uninstall.ps1",
        L"TsushimaVR-uninstall.bat", L"TsushimaVR-INSTALL.md", L"tsushimavr.asi", L"tsushimavr.ini",
        L"TsushimaVR.exe", L"TsushimaVR\\LICENSE", L"TsushimaVR\\THIRD_PARTY_NOTICES.md", L"TsushimaVR\\manifest.txt",
        L"TsushimaVR\\installed.txt",
    };
    return files;
}

// The ASI loader's names that an older install may have used. Only the pinned loader (by
// SHA-256) is the mod's.
inline bool LoaderName(const std::wstring& relative) {
    const std::wstring p = LowerW(relative);
    return p == L"d3d12.dll" || p == L"dinput8.dll";
}

struct Request {
    std::wstring game;          // with a trailing backslash
    std::string expectSha256;   // the zip's, from the release (empty: not checked here)
    std::string tag;            // the release's tag (for installed.txt)
    std::string asset;
    std::string stamp;          // "20261204-153012": the backup folder's name and installed.txt's date
    std::vector<std::wstring> oldFiles;  // more names of older installs (the dev switches)
    std::vector<std::wstring> keep;      // the player's settings: never moved, never written
    std::string loaderSha256 = kLoaderSha256;  // the pinned ASI loader (another only in tests)
    bool onlyNewer = false;     // an update: refused unless the release is newer than what is there
};

struct Result {
    bool ok = false;
    std::string error;
    std::vector<std::string> warnings;
    std::wstring backup;    // the dated backup folder, or empty when nothing was set aside
    std::string commit;     // the installed release's
    std::string oldInstall;  // what was there: "nothing", "development build", a tag or a commit
    bool exeReplaced = false;  // TsushimaVR.exe was there and was replaced
    size_t installed = 0, setAside = 0;
};

namespace detail {
inline bool InList(const std::vector<std::wstring>& list, const std::wstring& path) {
    const std::wstring p = LowerW(path);
    for (const std::wstring& x : list) {
        if (LowerW(x) == p) return true;
    }
    return false;
}
}  // namespace detail

// Installs a release zip (already in memory) into the game folder. Every step is logged.
inline Result InstallZip(Files& fs, Log& log, const std::string& zipBytes, const Request& req) {
    Result r;
    const auto fail = [&](const std::string& why) {
        r.ok = false;
        r.error = why;
        log.Line("install failed: " + why);
        return r;
    };
    const std::wstring& game = req.game;
    if (game.empty() || game.back() != L'\\') return fail("no game folder");
    if (!fs.Exists(game + L"GhostOfTsushima.exe")) return fail("GhostOfTsushima.exe is not in the game folder");
    if (req.stamp.empty() || !SafeName(req.stamp, 32)) return fail("no date for the backup folder");
    log.Line("install: into " + Narrow(game) + ", " + std::to_string(zipBytes.size()) + " bytes" +
             (req.tag.empty() ? std::string() : " (" + req.tag + ")"));

    // 1. The zip: its hash, its entries, its manifest, and every file against it.
    const std::string sha = archive::Sha256Hex(zipBytes);
    if (!req.expectSha256.empty() && sha != req.expectSha256) return fail("the zip's SHA-256 is not the release's");
    log.Line("check: zip sha256 " + sha + (req.expectSha256.empty() ? "" : " matches the release"));
    const archive::Zip zip = archive::ReadZip(zipBytes);
    if (!zip.error.empty()) return fail(zip.error);
    std::map<std::wstring, std::string> files;  // lower-case path -> bytes
    std::map<std::wstring, std::wstring> names;  // lower-case path -> as written
    for (const archive::Entry& e : zip.entries) {
        if (e.directory) continue;
        const std::wstring path = SafeRelative(e.name);
        if (path.empty() || GameFile(path)) return fail("a file in the zip that is not allowed: " + e.name);
        const std::wstring key = LowerW(path);
        if (files.count(key)) return fail("a file twice in the zip: " + e.name);
        std::string bytes, error;
        if (!archive::ExtractEntry(zipBytes, e, &bytes, &error)) return fail(error);
        files[key] = std::move(bytes);
        names[key] = path;
    }
    const std::wstring manifestKey = LowerW(kManifestPath);
    if (!files.count(manifestKey)) return fail("the zip has no TsushimaVR\\manifest.txt");
    const Manifest manifest = ParseManifest(files[manifestKey]);
    if (!manifest.ok) return fail(manifest.error);
    r.commit = manifest.commit;
    std::set<std::wstring> listed;
    for (const ManifestFile& f : manifest.files) {
        const std::wstring key = LowerW(f.path);
        listed.insert(key);
        const auto found = files.find(key);
        if (found == files.end()) return fail("the zip lacks a file its manifest lists: " + Narrow(f.path));
        if (archive::Sha256Hex(found->second) != f.sha256) return fail("a file does not match the manifest: " + Narrow(f.path));
    }
    for (const auto& [key, bytes] : files) {
        if (key != manifestKey && !listed.count(key)) return fail("a file in the zip that its manifest does not list: " + Narrow(names[key]));
    }
    if (!listed.count(L"tsushimavr.asi") || !listed.count(L"tsushimavr.exe")) {
        return fail("the zip is not a TsushimaVR release (no tsushimavr.asi or TsushimaVR.exe)");
    }
    log.Line("check: " + std::to_string(manifest.files.size()) + " files match the manifest of commit " + manifest.commit);

    // 2. What is there now.
    std::string text;
    Manifest old;
    if (fs.Read(game + kManifestPath, &text)) old = ParseManifest(text);
    std::string installedText;
    fs.Read(game + kInstalledPath, &installedText);
    const Local local = ReadLocal(fs.Exists(game + L"tsushimavr.asi"), text, installedText);
    r.oldInstall = local.manifest ? (!local.tag.empty() ? local.tag : "commit " + local.commit)
                   : local.mod   ? "development build"
                                 : "nothing";
    log.Line("found: " + r.oldInstall + " in the game folder");
    if (req.onlyNewer) {
        const std::string newTag = !manifest.tag.empty() ? manifest.tag : req.tag;
        if (!manifest.tag.empty() && !req.tag.empty() && manifest.tag != req.tag) {
            return fail("the zip's manifest is for " + manifest.tag + ", not " + req.tag);
        }
        const std::string why = NotNewerError(local.tag, newTag);
        if (!why.empty()) return fail(why);
        log.Line("check: " + newTag + " is newer than " + local.tag);
    }

    // 3. The plan: the new files, and the old ones that go.
    std::vector<std::wstring> install;  // relative paths, as written
    for (const auto& [key, bytes] : files) install.push_back(names[key]);
    std::vector<std::wstring> skipped;
    for (const std::wstring& p : install) {
        if (detail::InList(req.keep, p)) {
            skipped.push_back(p);
            log.Line("keep: " + Narrow(p) + " is the player's: not written");
            continue;
        }
        if (LoaderName(p)) {
            std::string there;
            if (fs.Read(game + p, &there)) {
                const std::string h = archive::Sha256Hex(there);
                if (h != req.loaderSha256 && h != archive::Sha256Hex(files[LowerW(p)])) {
                    skipped.push_back(p);
                    const std::string w = Narrow(p) + " in the game folder is not the mod's ASI loader (another mod's?): it was left as it is, so the mod may not load. Move it out and install again if the mod does not start.";
                    r.warnings.push_back(w);
                    log.Line("warning: " + w);
                }
            }
        }
    }
    install.erase(std::remove_if(install.begin(), install.end(),
                                 [&](const std::wstring& p) { return detail::InList(skipped, p); }),
                  install.end());
    std::vector<std::wstring> stale;
    const auto consider = [&](const std::wstring& p, const char* why) {
        if (p.empty() || GameFile(p) || detail::InList(req.keep, p) || detail::InList(install, p) ||
            detail::InList(skipped, p) || detail::InList(stale, p) || !fs.Exists(game + p)) {
            return;
        }
        if (LoaderName(p)) {
            std::string there;
            if (!fs.Read(game + p, &there) || archive::Sha256Hex(there) != req.loaderSha256) {
                log.Line("left: " + Narrow(p) + " is not the pinned ASI loader");
                if (LowerW(p) == L"dinput8.dll") {
                    r.warnings.push_back("dinput8.dll in the game folder is not the mod's ASI loader: it was left as it is.");
                }
                return;
            }
        }
        stale.push_back(p);
        log.Line("old: " + Narrow(p) + " (" + why + ")");
    };
    for (const ManifestFile& f : old.files) consider(f.path, "in the old manifest");
    for (const std::wstring& p : KnownOldFiles()) consider(p, "a file of older releases");
    consider(L"dinput8.dll", "an older loader name");
    for (const std::wstring& p : req.oldFiles) {
        const std::wstring safe = SafeRelative(Narrow(p));
        if (!safe.empty()) consider(safe, "a development file");
    }

    // 4. Staging: every new file, written and read back.
    const std::wstring staging = game + kStagingDir;
    if (!fs.RemoveTree(staging) || !fs.MakeDirs(staging)) return fail("the staging folder could not be made");
    for (const std::wstring& p : install) {
        const std::string& bytes = files[LowerW(p)];
        std::string back;
        if (!fs.MakeDirs(ParentOf(staging + p)) || !fs.Write(staging + p, bytes) || !fs.Read(staging + p, &back) ||
            back != bytes) {
            fs.RemoveTree(staging);
            return fail("could not write " + Narrow(p) + " to the staging folder");
        }
    }
    log.Line("staged: " + std::to_string(install.size()) + " files in " + Narrow(staging));

    // 5. Old files into the backup, new ones in. Any failure puts everything back.
    const std::wstring backup = game + kModFolder + kBackupPrefix + WidenAscii(req.stamp) + L"\\";
    std::vector<std::wstring> movedAside, placed;
    const auto rollback = [&](const std::string& why) {
        log.Line("rolling back: " + why);
        for (auto it = placed.rbegin(); it != placed.rend(); ++it) {
            const bool ok = fs.Remove(game + *it);
            log.Line(std::string(ok ? "  removed " : "  COULD NOT REMOVE ") + Narrow(*it));
        }
        for (auto it = movedAside.rbegin(); it != movedAside.rend(); ++it) {
            const bool ok = fs.MakeDirs(ParentOf(game + *it)) && fs.Move(backup + *it, game + *it);
            log.Line(std::string(ok ? "  put back " : "  COULD NOT PUT BACK ") + Narrow(*it) +
                     (ok ? "" : " (it is in " + Narrow(backup) + ")"));
        }
        fs.RemoveTree(staging);
        if (std::all_of(movedAside.begin(), movedAside.end(), [&](const std::wstring& p) { return fs.Exists(game + p); })) {
            fs.RemoveTree(backup);
        }
        return fail(why);
    };
    std::vector<std::wstring> aside = stale;
    for (const std::wstring& p : install) {
        if (fs.Exists(game + p)) aside.push_back(p);
    }
    for (const std::wstring& p : aside) {
        if (!fs.MakeDirs(ParentOf(backup + p)) || !fs.Move(game + p, backup + p)) {
            return rollback("could not move " + Narrow(p) + " to the backup folder (is it open?)");
        }
        movedAside.push_back(p);
        if (LowerW(p) == L"tsushimavr.exe") r.exeReplaced = true;
        log.Line("set aside: " + Narrow(p) + " -> " + Narrow(backup + p));
    }
    for (const std::wstring& p : install) {
        if (!fs.MakeDirs(ParentOf(game + p)) || !fs.Move(staging + p, game + p)) {
            return rollback("could not move " + Narrow(p) + " into the game folder");
        }
        placed.push_back(p);
        log.Line("installed: " + Narrow(p));
    }

    // 6. Done: what was installed, and the tidying up.
    Installed i;
    i.tag = !manifest.tag.empty() ? manifest.tag : req.tag;
    i.commit = manifest.commit;
    i.asset = req.asset;
    if (!fs.Write(game + kInstalledPath, InstalledText(i, req.stamp))) {
        r.warnings.push_back("TsushimaVR\\installed.txt could not be written: the update check may not know the version.");
        log.Line("warning: installed.txt could not be written");
    }
    fs.RemoveTree(staging);
    r.setAside = movedAside.size();
    r.installed = placed.size();
    if (movedAside.empty()) {
        fs.RemoveTree(backup);
    } else {
        r.backup = backup;
    }
    // Older backups: the newest kBackupsKept stay (the running launcher may hold one).
    std::vector<std::wstring> backups;
    for (const std::wstring& name : fs.Folders(game + kModFolder)) {
        if (name.rfind(kBackupPrefix, 0) == 0) backups.push_back(name);
    }
    std::sort(backups.begin(), backups.end());
    for (size_t n = 0; n + kBackupsKept < backups.size(); ++n) {
        const bool gone = fs.RemoveTree(game + kModFolder + backups[n] + L"\\");
        log.Line(std::string(gone ? "removed old backup " : "could not remove old backup ") + Narrow(backups[n]));
    }
    r.ok = true;
    log.Line("install done: " + std::to_string(r.installed) + " files installed, " + std::to_string(r.setAside) +
             " set aside" + (r.backup.empty() ? "" : " in " + Narrow(r.backup)) + ", commit " + manifest.commit);
    return r;
}

}  // namespace tsv::installer
