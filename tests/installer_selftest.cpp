// Offline checks for the launcher's installer and update check (src/launcher/Installer.h,
// Archive.h, Json.h): SHA-256, CRC-32, DEFLATE, the zip reader, the JSON reader, versions,
// GitHub's release list, the manifest, what to offer, the dependency check, and installs
// into a fake game folder (fresh, over an old install, with a failure that rolls back, and
// with zips that must be refused). The network and the files are fakes: nothing is
// downloaded and nothing is written to disk.
//
//   build\bin\installer_selftest.exe [path\to\TsushimaVR-*.zip]
//
// With a real release zip, it also installs that zip into a fake folder.

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "launcher/Archive.h"
#include "launcher/Installer.h"
#include "launcher/Json.h"

using namespace tsv;
using namespace tsv::installer;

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

// Made by Python zlib (raw DEFLATE, wbits -15): compressobj(9, DEFLATED, -15, 9, Z_FIXED) of
// "hello hello hello hello, TsushimaVR"; level 9 of 200 lines "line N: the quick brown fox
// jumps over the lazy dog\n" (dynamic Huffman); level 0 of "stored block bytes".
const unsigned char kFixedDeflate[] = {0xcb,0x48,0xcd,0xc9,0xc9,0x57,0xc8,0x40,0x27,0x75,0x14,0x42,0x8a,0x4b,0x8b,0x33,0x32,0x73,0x13,0xc3,0x82,0x00};
const unsigned char kDynamicDeflate[] = {0x9d,0xda,0xcb,0x71,0x13,0x41,0x00,0x45,0xd1,0x3d,0x51,0x4c,0x08,0xf3,0xfa,0xdf,0x64,0xc3,0x47,0x80,0x41,0x58,0x60,0x63,0xc0,0x8e,0x9e,0x82,0x0c,0x38,0x6b,0xd5,0x5b,0xe9,0x94,0x34,0x73,0xbb,0xaf,0x77,0xf7,0x97,0xe3,0x7c,0x7d,0xfc,0xf8,0x74,0x39,0xbe,0x3f,0xdd,0xbd,0xfb,0x72,0xbc,0x7d,0xb8,0xfd,0xba,0x3f,0x3e,0xdc,0x7e,0x1f,0x9f,0x9f,0xbe,0x7e,0x7b,0x3c,0x6e,0x3f,0x2f,0x0f,0xff,0x3e,0xbe,0xbe,0x79,0x79,0x3e,0xde,0xdf,0x3e,0xbe,0xba,0xfe,0xdd,0x04,0x36,0x05,0x36,0x15,0x36,0x0d,0x36,0x1d,0x36,0x03,0x36,0x13,0x36,0x0b,0x36,0x5b,0xbe,0x53,0x82,0x20,0x12,0x22,0x14,0x22,0x16,0x22,0x18,0x22,0x1a,0x22,0x1c,0x22,0x1e,0x22,0x20,0x22,0x22,0x8a,0x88,0x28,0xf4,0xdb,0x20,0x22,0x8a,0x88,0x28,0x22,0xa2,0x88,0x88,0x22,0x22,0x8a,0x88,0x28,0x22,0xa2,0x88,0x88,0x2a,0x22,0xaa,0x88,0xa8,0xf4,0x77,0x21,0x22,0xaa,0x88,0xa8,0x22,0xa2,0x8a,0x88,0x2a,0x22,0xaa,0x88,0xa8,0x22,0xa2,0x89,0x88,0x26,0x22,0x9a,0x88,0x68,0xf4,0x04,0x21,0x22,0x9a,0x88,0x68,0x22,0xa2,0x89,0x88,0x26,0x22,0x9a,0x88,0xe8,0x22,0xa2,0x8b,0x88,0x2e,0x22,0xba,0x88,0xe8,0xf4,0x50,0x29,0x22,0xba,0x88,0xe8,0x22,0xa2,0x8b,0x88,0x2e,0x22,0x86,0x88,0x18,0x22,0x62,0x88,0x88,0x21,0x22,0x86,0x88,0x18,0xf4,0x9e,0x21,0x22,0x86,0x88,0x18,0x22,0x62,0x88,0x88,0x29,0x22,0xa6,0x88,0x98,0x22,0x62,0x8a,0x88,0x29,0x22,0xa6,0x88,0x98,0xf4,0xea,0x29,0x22,0xa6,0x88,0x98,0x22,0x62,0x89,0x88,0x25,0x22,0x96,0x88,0x58,0x22,0x62,0x89,0x88,0x25,0x22,0x96,0x88,0x58,0x54,0x23,0x44,0xc4,0x12,0x11,0x5b,0x44,0x6c,0x11,0xb1,0x45,0xc4,0x16,0x11,0x5b,0x44,0x6c,0x11,0xb1,0x45,0xc4,0x16,0x11,0x9b,0x02,0x95,0x15,0x2a,0x4a,0x54,0x27,0x35,0xaa,0x93,0x22,0xd5,0x49,0x95,0xea,0xa4,0x4c,0x75,0x52,0xa7,0x3a,0x29,0x54,0x9d,0x54,0xaa,0x4e,0x4a,0x55,0x27,0xd9,0xc0,0x7c,0x49,0x36,0x2c,0x60,0x5a,0xc1,0xb4,0x84,0x69,0x0d,0xd3,0x22,0xa6,0x55,0x4c,0xcb,0x98,0xd4,0x31,0x43,0x21,0x33,0xc5,0xda,0x36,0xd9,0xa0,0x96,0x19,0x8a,0x99,0xa1,0x9a,0x19,0xca,0x99,0xa1,0x9e,0x19,0x0a,0x9a,0xa1,0xa2,0x19,0x4a,0x9a,0xa1,0xa6,0x99,0x6a,0x07,0x1f,0x64,0x83,0xb2,0x66,0xa8,0x6b,0x86,0xc2,0x66,0xa8,0x6c,0x86,0xd2,0x66,0xa8,0x6d,0x86,0xe2,0x66,0xa8,0x6e,0x86,0xf2,0x66,0x9a,0x9d,0x8a,0x91,0x0d,0x2a,0x9c,0xa1,0xc4,0x19,0x6a,0x9c,0xa1,0xc8,0x19,0xaa,0x9c,0xa1,0xcc,0x19,0xea,0x9c,0xa1,0xd0,0x19,0x2a,0x9d,0xe9,0x76,0x64,0x4a,0x36,0x28,0x76,0x86,0x6a,0x67,0x28,0x77,0x86,0x7a,0x67,0x28,0x78,0x86,0x8a,0x67,0x28,0x79,0x86,0x9a,0x67,0x28,0x7a,0x66,0xd8,0x79,0x3a,0xd9,0xa0,0xee,0x19,0x0a,0x9f,0xa1,0xf2,0x19,0x4a,0x9f,0xa1,0xf6,0x19,0x8a,0x9f,0xa1,0xfa,0x19,0xca,0x9f,0xa1,0xfe,0x99,0x69,0x97,0x2d,0xc8,0x06,0x25,0xd0,0x50,0x03,0x0d,0x45,0xd0,0x50,0x05,0x0d,0x65,0xd0,0x50,0x07,0x0d,0x85,0xd0,0x50,0x09,0x0d,0xa5,0xd0,0x2c,0xbb,0x89,0x43,0x36,0xa8,0x86,0x86,0x72,0x68,0xa8,0x87,0x86,0x82,0x68,0xa8,0x88,0x86,0x92,0x68,0xa8,0x89,0x86,0xa2,0x68,0xa8,0x8a,0x66,0xdb,0x35,0xad,0xff,0xb4,0xf1,0x07};
const unsigned char kStoredDeflate[] = {0x01,0x12,0x00,0xed,0xff,0x73,0x74,0x6f,0x72,0x65,0x64,0x20,0x62,0x6c,0x6f,0x63,0x6b,0x20,0x62,0x79,0x74,0x65,0x73};
const unsigned kDynamicCrc = 0xf2392df3u;
const size_t kDynamicSize = 10690;

std::string DynamicText() {
    std::string s;
    for (int i = 0; i < 200; ++i) s += "line " + std::to_string(i) + ": the quick brown fox jumps over the lazy dog\n";
    return s;
}

// --- A zip writer for the fixtures ------------------------------------------------------------

struct ZipItem {
    std::string name;
    std::string data;           // uncompressed
    std::string deflated;       // when not empty: stored with method 8 and these bytes
    uint16_t flags = 0;
    uint16_t method = 0xFFFF;   // to force a method
};

void Put16(std::string* s, uint32_t v) {
    s->push_back(static_cast<char>(v & 0xFF));
    s->push_back(static_cast<char>((v >> 8) & 0xFF));
}
void Put32(std::string* s, uint32_t v) {
    Put16(s, v & 0xFFFF);
    Put16(s, v >> 16);
}

std::string MakeZip(const std::vector<ZipItem>& items) {
    std::string out, central;
    for (const ZipItem& it : items) {
        const uint16_t method = it.method != 0xFFFF ? it.method : it.deflated.empty() ? 0 : 8;
        const std::string& body = it.deflated.empty() ? it.data : it.deflated;
        const uint32_t crc = archive::Crc32(it.data);
        const uint32_t offset = static_cast<uint32_t>(out.size());
        Put32(&out, 0x04034b50);
        Put16(&out, 20);
        Put16(&out, it.flags);
        Put16(&out, method);
        Put16(&out, 0);
        Put16(&out, 0);
        Put32(&out, crc);
        Put32(&out, static_cast<uint32_t>(body.size()));
        Put32(&out, static_cast<uint32_t>(it.data.size()));
        Put16(&out, static_cast<uint32_t>(it.name.size()));
        Put16(&out, 0);
        out += it.name;
        out += body;
        Put32(&central, 0x02014b50);
        Put16(&central, 20);
        Put16(&central, 20);
        Put16(&central, it.flags);
        Put16(&central, method);
        Put16(&central, 0);
        Put16(&central, 0);
        Put32(&central, crc);
        Put32(&central, static_cast<uint32_t>(body.size()));
        Put32(&central, static_cast<uint32_t>(it.data.size()));
        Put16(&central, static_cast<uint32_t>(it.name.size()));
        Put16(&central, 0);
        Put16(&central, 0);
        Put16(&central, 0);
        Put16(&central, 0);
        Put32(&central, 0);
        Put32(&central, offset);
        central += it.name;
    }
    const uint32_t cdOffset = static_cast<uint32_t>(out.size());
    out += central;
    Put32(&out, 0x06054b50);
    Put16(&out, 0);
    Put16(&out, 0);
    Put16(&out, static_cast<uint32_t>(items.size()));
    Put16(&out, static_cast<uint32_t>(items.size()));
    Put32(&out, static_cast<uint32_t>(central.size()));
    Put32(&out, cdOffset);
    Put16(&out, 0);
    return out;
}

// --- Fakes: the network, the files, the log ----------------------------------------------------

struct MemoryLog : Log {
    std::vector<std::string> lines;
    void Line(const std::string& text) override { lines.push_back(text); }
    bool Has(const std::string& part) const {
        for (const std::string& l : lines) {
            if (l.find(part) != std::string::npos) return true;
        }
        return false;
    }
};

struct FakeHttp : Http {
    std::map<std::string, std::string> answers;  // host + path -> body
    std::vector<std::string> asked;
    bool Get(const std::string& host, const std::string& path, const std::string&, size_t limit, std::string* body,
             std::string* error, void (*progress)(void*, size_t, size_t), void* context) override {
        asked.push_back(host + path);
        if (!HostAllowed(host)) {
            *error = "host not allowed";
            return false;
        }
        const auto found = answers.find(host + path);
        if (found == answers.end()) {
            *error = "HTTP 404";
            return false;
        }
        if (found->second.size() > limit) {
            *error = "too large";
            return false;
        }
        *body = found->second;
        if (progress) progress(context, body->size(), body->size());
        return true;
    }
};

struct FakeFiles : Files {
    std::map<std::wstring, std::pair<std::wstring, std::string>> files;  // lower path -> (path, data)
    std::set<std::wstring> dirs;                                         // lower, with a trailing backslash
    int moves = 0;
    int failMoveAt = -1;              // the Nth Move (from 1) fails
    std::set<std::wstring> locked;    // lower paths that cannot be moved or removed
    int writes = 0;

    static std::wstring Key(const std::wstring& p) { return LowerW(p); }
    bool ParentThere(const std::wstring& path) {
        const std::wstring parent = ParentOf(path);
        return parent.empty() || dirs.count(Key(parent)) > 0;
    }
    void Put(const std::wstring& path, const std::string& data) {
        MakeDirs(ParentOf(path));
        files[Key(path)] = {path, data};
    }
    std::string Get(const std::wstring& path) const {
        const auto f = files.find(Key(path));
        return f == files.end() ? std::string("<missing>") : f->second.second;
    }

    bool Exists(const std::wstring& path) override {
        return files.count(Key(path)) > 0 || dirs.count(Key(path)) > 0 || dirs.count(Key(path + L"\\")) > 0;
    }
    bool Read(const std::wstring& path, std::string* data) override {
        const auto f = files.find(Key(path));
        if (f == files.end()) return false;
        *data = f->second.second;
        return true;
    }
    bool Write(const std::wstring& path, const std::string& data) override {
        ++writes;
        if (!ParentThere(path) || locked.count(Key(path))) return false;
        files[Key(path)] = {path, data};
        return true;
    }
    bool MakeDirs(const std::wstring& dir) override {
        std::wstring d = dir;
        if (d.empty()) return true;
        if (d.back() != L'\\') d += L'\\';
        for (size_t at = d.find(L'\\'); at != std::wstring::npos; at = d.find(L'\\', at + 1)) {
            dirs.insert(Key(d.substr(0, at + 1)));
        }
        return true;
    }
    bool Move(const std::wstring& from, const std::wstring& to) override {
        ++moves;
        if (moves == failMoveAt) return false;
        const auto f = files.find(Key(from));
        if (f == files.end() || files.count(Key(to)) || !ParentThere(to) || locked.count(Key(from))) return false;
        const std::string data = f->second.second;
        files.erase(f);
        files[Key(to)] = {to, data};
        return true;
    }
    bool Remove(const std::wstring& path) override {
        if (locked.count(Key(path))) return false;
        return files.erase(Key(path)) > 0 || true;
    }
    bool RemoveTree(const std::wstring& dir) override {
        std::wstring d = Key(dir);
        if (d.back() != L'\\') d += L'\\';
        bool all = true;
        for (auto it = files.begin(); it != files.end();) {
            if (it->first.rfind(d, 0) == 0) {
                if (locked.count(it->first)) {
                    all = false;
                    ++it;
                    continue;
                }
                it = files.erase(it);
            } else {
                ++it;
            }
        }
        if (all) {
            for (auto it = dirs.begin(); it != dirs.end();) {
                it = it->rfind(d, 0) == 0 ? dirs.erase(it) : std::next(it);
            }
        }
        return all;
    }
    std::vector<std::wstring> Folders(const std::wstring& dir) override {
        std::set<std::wstring> names;
        std::wstring d = Key(dir);
        if (d.back() != L'\\') d += L'\\';
        for (const std::wstring& x : dirs) {
            if (x.size() > d.size() && x.rfind(d, 0) == 0) {
                names.insert(x.substr(d.size(), x.find(L'\\', d.size()) - d.size()));
            }
        }
        return {names.begin(), names.end()};
    }
    // Every file under the game folder, outside the mod's own working folders.
    std::map<std::wstring, std::string> Snapshot() const {
        std::map<std::wstring, std::string> s;
        for (const auto& [k, v] : files) s[k] = v.second;
        return s;
    }
};

// --- A release, as tools/dev_release.ps1 makes it --------------------------------------------------

const std::wstring kGame = L"D:\\Games\\Ghost\\";

struct Fixture {
    std::map<std::string, std::string> files;  // zip path -> data
    std::string commit = "4f29bcb11edaa0ba4273bb43781b7e4b6a3fba2e";
    std::string tag;
    std::string extraZipName;  // a file in the zip that the manifest does not list
    std::string badHashFor;    // a manifest line whose hash is wrong
    std::string missingFromZip;  // a file the manifest lists that the zip lacks
    bool deflateAsi = false;
};

Fixture MakeRelease(const std::string& version) {
    Fixture f;
    f.files["tsushimavr.asi"] = "ASI " + version;
    f.files["tsushimavr.ini"] = "[Probe]\nLogModules=1\n";
    f.files["d3d12.dll"] = "the pinned ASI loader";
    f.files["TsushimaVR.exe"] = "EXE " + version;
    f.files["TsushimaVR-uninstall.ps1"] = "# uninstall " + version;
    f.files["TsushimaVR-uninstall.bat"] = "@echo off";
    f.files["TsushimaVR-INSTALL.md"] = "# Installing " + version;
    f.files["TsushimaVR\\LICENSE"] = "MIT";
    f.files["TsushimaVR\\THIRD_PARTY_NOTICES.md"] = "notices";
    return f;
}

std::string ManifestText(const Fixture& f) {
    std::string m = "\xEF\xBB\xBFTsushimaVR dev release\r\ncommit: " + f.commit + "\r\n";
    if (!f.tag.empty()) m += "tag: " + f.tag + "\r\n";
    m += "subject: test\r\nbuilt: 2026-12-04 10:00\r\n\r\nself-tests:\r\nlauncher_selftest: pass\r\n\r\nfiles (sha256):\r\n";
    for (const auto& [name, data] : f.files) {
        std::string sha = archive::Sha256Hex(data);
        if (name == f.badHashFor) sha[0] = sha[0] == '0' ? '1' : '0';
        m += sha + "  " + name + "\r\n";
    }
    return m;
}

std::string ZipOf(const Fixture& f) {
    std::vector<ZipItem> items;
    for (const auto& [name, data] : f.files) {
        if (name == f.missingFromZip) continue;
        ZipItem it;
        it.name = name;
        it.data = data;
        if (f.deflateAsi && name == "assets\\big.txt") {
            it.deflated.assign(reinterpret_cast<const char*>(kDynamicDeflate), sizeof(kDynamicDeflate));
        }
        items.push_back(it);
    }
    ZipItem m;
    m.name = "TsushimaVR\\manifest.txt";
    m.data = ManifestText(f);
    items.push_back(m);
    if (!f.extraZipName.empty()) {
        ZipItem x;
        x.name = f.extraZipName;
        x.data = "extra";
        items.push_back(x);
    }
    return MakeZip(items);
}

Request RequestFor(const std::string& stamp) {
    Request r;
    r.game = kGame;
    r.stamp = stamp;
    r.tag = "v0.1.0-alpha-rc2";
    r.asset = "TsushimaVR-alpha-v0.1.0-rc2.zip";
    r.oldFiles = {L"camera_yaw.txt", L"body_test.txt", L"..\\evil.txt"};
    r.keep = {L"tsushimavr_launcher.ini", L"flat_mode.txt", L"xr_runtime.txt", L"real_hits.txt",
              L"more_attackers.txt", L"no_sword_draw.txt"};
    return r;
}

FakeFiles EmptyGame() {
    FakeFiles fs;
    fs.Put(kGame + L"GhostOfTsushima.exe", "the game");
    fs.Put(kGame + L"steam_api64.dll", "steam");
    return fs;
}

// --- Tests ---------------------------------------------------------------------------------------------

void TestHashes() {
    Check("sha256: empty", archive::Sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    Check("sha256: abc", archive::Sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    Check("sha256: two blocks",
          archive::Sha256Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
              "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    Check("sha256: a million a",
          archive::Sha256Hex(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    archive::Sha256 h;  // in pieces
    const std::string text = "The quick brown fox jumps over the lazy dog";
    for (char c : text) h.Update(&c, 1);
    Check("sha256: in pieces", h.HexDigest() == "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592");
    Check("crc32: 123456789", archive::Crc32(std::string("123456789")) == 0xCBF43926u);
    Check("crc32: empty", archive::Crc32(std::string()) == 0);
}

void TestInflate() {
    std::string out;
    Check("inflate: fixed", archive::Inflate(kFixedDeflate, sizeof(kFixedDeflate), 1000, &out) &&
                                out == "hello hello hello hello, TsushimaVR");
    Check("inflate: dynamic", archive::Inflate(kDynamicDeflate, sizeof(kDynamicDeflate), 1 << 20, &out) &&
                                  out.size() == kDynamicSize && archive::Crc32(out) == kDynamicCrc && out == DynamicText());
    Check("inflate: stored", archive::Inflate(kStoredDeflate, sizeof(kStoredDeflate), 1000, &out) &&
                                 out == "stored block bytes");
    Check("inflate: the limit holds", !archive::Inflate(kDynamicDeflate, sizeof(kDynamicDeflate), 1000, &out));
    for (size_t cut : {size_t(0), size_t(1), size_t(10), sizeof(kDynamicDeflate) / 2, sizeof(kDynamicDeflate) - 1}) {
        Check("inflate: cut short fails", !archive::Inflate(kDynamicDeflate, cut, 1 << 20, &out));
    }
    const unsigned char reserved[] = {0x07, 0x00};  // last block, type 3
    Check("inflate: block type 3 fails", !archive::Inflate(reserved, sizeof(reserved), 100, &out));
    unsigned char badStored[sizeof(kStoredDeflate)];
    std::memcpy(badStored, kStoredDeflate, sizeof(badStored));
    badStored[3] ^= 0xFF;  // NLEN no longer the complement
    Check("inflate: stored length check", !archive::Inflate(badStored, sizeof(badStored), 100, &out));
    // Random bytes never crash and never go past the limit.
    uint32_t seed = 12345;
    int survived = 0;
    for (int n = 0; n < 2000; ++n) {
        unsigned char junk[64];
        for (unsigned char& b : junk) {
            seed = seed * 1103515245u + 12345u;
            b = static_cast<unsigned char>(seed >> 16);
        }
        archive::Inflate(junk, sizeof(junk), 4096, &out);
        survived += out.size() <= 4096 ? 1 : 0;
    }
    Check("inflate: junk stays in its limit", survived == 2000);
}

void TestZip() {
    ZipItem a{"a.txt", "alpha"};
    ZipItem b{"TsushimaVR\\b.txt", DynamicText(), std::string(reinterpret_cast<const char*>(kDynamicDeflate), sizeof(kDynamicDeflate))};
    ZipItem dir{"TsushimaVR\\", ""};
    const std::string zip = MakeZip({a, b, dir});
    archive::Zip z = archive::ReadZip(zip);
    Check("zip: read", z.error.empty() && z.entries.size() == 3);
    std::string out, error;
    Check("zip: stored entry", archive::ExtractEntry(zip, z.entries[0], &out, &error) && out == "alpha");
    Check("zip: deflated entry", archive::ExtractEntry(zip, z.entries[1], &out, &error) && out == DynamicText());
    Check("zip: a folder", z.entries[2].directory);
    Check("zip: not a zip", !archive::ReadZip("hello world, this is not a zip file").error.empty());
    Check("zip: empty", !archive::ReadZip("").error.empty());
    ZipItem enc = a;
    enc.flags = 1;
    Check("zip: encrypted refused", !archive::ReadZip(MakeZip({enc})).error.empty());
    ZipItem odd = a;
    odd.method = 12;  // bzip2
    Check("zip: other methods refused", !archive::ReadZip(MakeZip({odd})).error.empty());
    std::vector<ZipItem> many(70, a);
    Check("zip: too many entries", !archive::ReadZip(MakeZip(many)).error.empty());
    archive::Limits small;
    small.maxEntry = 100;
    Check("zip: a file over the limit", !archive::ReadZip(zip, small).error.empty());
    small = {};
    small.maxTotal = 1000;
    Check("zip: the total over the limit", !archive::ReadZip(zip, small).error.empty());
    small = {};
    small.maxZip = 10;
    Check("zip: the zip over the limit", !archive::ReadZip(zip, small).error.empty());
    // A changed byte in the data: the CRC catches it.
    std::string bad = zip;
    bad[30 + 5] ^= 0x01;  // "alpha" in the first entry
    z = archive::ReadZip(bad);
    Check("zip: the CRC catches a changed byte", z.error.empty() && !archive::ExtractEntry(bad, z.entries[0], &out, &error));
    // A cut-off zip.
    Check("zip: cut off", !archive::ReadZip(zip.substr(0, zip.size() - 30)).error.empty());
}

void TestJson() {
    json::Value v;
    std::string error;
    Check("json: object", json::Parse(R"({"a": [1, 2.5, -3e2], "b": "x\"y\\z\u00e9\ud83d\ude00", "c": true, "d": null})", &v, &error));
    Check("json: members", v["a"].items.size() == 3 && v["a"].items[0].Integer() == 1 && v["c"].IsTrue() &&
                               v["d"].type == json::Value::Type::Null && v["missing"].type == json::Value::Type::Null);
    Check("json: escapes", v["b"].text == "x\"y\\z\xC3\xA9\xF0\x9F\x98\x80");
    for (const char* bad : {"", "{", "[1,]", "{\"a\":}", "{\"a\" 1}", "\"\\ud800\"", "\"a\nb\"", "01x", "[1] 2", "tru",
                            "{\"a\":1,}", "\"\\q\""}) {
        Check("json: refuses bad input", !json::Parse(bad, &v, &error));
    }
    std::string deep(100, '[');
    deep += std::string(100, ']');
    Check("json: too deep", !json::Parse(deep, &v, &error));
    Check("json: not too deep", json::Parse(std::string(20, '[') + std::string(20, ']'), &v, &error));
    Check("json: integer", v.Integer() == -1);
}

void TestVersions() {
    Check("version: parse", ParseVersion("v0.1.0-alpha-rc1").ok && ParseVersion("v0.1.0-alpha-rc1").pre == "alpha-rc1");
    Check("version: no v", ParseVersion("1.2.3").ok && ParseVersion("1.2.3").major == 1);
    for (const char* bad : {"", "v", "v1", "v1.2", "v1.2.x", "dev-20261203-faf12e0", "v1.2.3-", "v1.2.3junk", "latest"}) {
        Check("version: refuses", !ParseVersion(bad).ok);
    }
    const auto less = [](const char* a, const char* b) { return CompareTags(a, b) < 0 && CompareTags(b, a) > 0; };
    Check("version: rc1 < rc2", less("v0.1.0-alpha-rc1", "v0.1.0-alpha-rc2"));
    Check("version: rc9 < rc10", less("v0.1.0-alpha-rc9", "v0.1.0-alpha-rc10"));
    Check("version: rc < its alpha", less("v0.1.0-alpha-rc2", "v0.1.0-alpha"));
    Check("version: alpha < beta", less("v0.1.0-alpha", "v0.1.0-beta"));
    Check("version: beta < rc", less("v0.1.0-beta", "v0.1.0-rc1"));
    Check("version: pre < final", less("v0.1.0-rc1", "v0.1.0"));
    Check("version: 0.1.0 < 0.1.1", less("v0.1.0", "v0.1.1-alpha"));
    Check("version: 0.9 < 0.10", less("v0.9.0", "v0.10.0"));
    Check("version: alpha.1 < alpha.2", less("v1.0.0-alpha.1", "v1.0.0-alpha.2"));
    Check("version: same", CompareTags("v0.1.0-alpha-rc1", "0.1.0-alpha-rc1") == 0);
    Check("version: build metadata ignored", CompareTags("v1.0.0+abc", "v1.0.0") == 0);
}

std::string ReleaseJson(const std::string& tag, bool pre, bool draft, const std::string& asset, long long size,
                        const std::string& digest) {
    return "{\"tag_name\":\"" + tag + "\",\"name\":\"n\",\"prerelease\":" + (pre ? "true" : "false") +
           ",\"draft\":" + (draft ? "true" : "false") + ",\"assets\":[{\"name\":\"notes.txt\",\"size\":5}," +
           "{\"name\":\"" + asset + "\",\"size\":" + std::to_string(size) + ",\"digest\":\"" + digest +
           "\",\"browser_download_url\":\"https://evil.example/x.zip\"}]}";
}

const std::string kSha = "496c0e1dc54a561519db760eab1c57439e67e24090f84a621eee84d0e827eb89";

void TestReleases() {
    std::string error;
    const std::string list = "[" +
        ReleaseJson("v0.1.0-alpha-rc1", true, false, "TsushimaVR-alpha-v0.1.0-rc1.zip", 2354527, "sha256:" + kSha) + "," +
        ReleaseJson("v0.2.0-alpha", true, true, "TsushimaVR-alpha-v0.2.0.zip", 100, "sha256:" + kSha) + "," +  // a draft
        ReleaseJson("v0.1.5", false, false, "TsushimaVR-v0.1.5.zip", 100, "") + "," +                          // no digest
        ReleaseJson("v0.1.4", false, false, "Other.zip", 100, "sha256:" + kSha) + "," +                          // not our zip
        ReleaseJson("v0.1.3/../../x", false, false, "TsushimaVR-x.zip", 100, "sha256:" + kSha) + "," +          // bad tag
        ReleaseJson("v0.1.0-alpha-rc2", true, false, "TsushimaVR-alpha-v0.1.0-rc2.zip", 2400000, "sha256:" + kSha) + "]";
    const std::vector<Release> releases = ParseReleases(list, &error);
    Check("releases: parsed", error.empty() && releases.size() == 5);
    const Release* latest = PickLatest(releases, true);
    Check("releases: the newest installable", latest && latest->tag == "v0.1.0-alpha-rc2" && latest->zip.sha256 == kSha);
    Check("releases: no pre-releases when not asked", PickLatest(releases, false) == nullptr);
    Check("releases: the URL is made here", latest &&
              DownloadPath(*latest) == "/endynamoo/tsushimavr/releases/download/v0.1.0-alpha-rc2/TsushimaVR-alpha-v0.1.0-rc2.zip");
    Check("releases: one object", ParseReleases(ReleaseJson("v1.0.0", false, false, "TsushimaVR-v1.zip", 5, "sha256:" + kSha), &error).size() == 1);
    ParseReleases("{\"message\": \"API rate limit exceeded\"}", &error);
    Check("releases: an error answer has none", PickLatest(ParseReleases("{\"message\": \"rate limit\"}", &error), true) == nullptr);
    ParseReleases("<html>", &error);
    Check("releases: not JSON", !error.empty());
    Check("releases: digest", DigestSha256("sha256:" + kSha) == kSha && DigestSha256("md5:abc").empty() &&
                                  DigestSha256("sha256:1234").empty());
    Check("releases: size limits", PickLatest(ParseReleases("[" + ReleaseJson("v9.0.0", false, false, "TsushimaVR-v9.zip",
                                                                               static_cast<long long>(kMaxZip) + 1, "sha256:" + kSha) + "]", &error), true) == nullptr);
    Check("hosts: GitHub's own", HostAllowed("api.github.com") && HostAllowed("GitHub.com") &&
                                     HostAllowed("objects.githubusercontent.com") &&
                                     HostAllowed("release-assets.githubusercontent.com"));
    Check("hosts: no others", !HostAllowed("evil.example") && !HostAllowed("github.com.evil.example") &&
                                  !HostAllowed("raw.githubusercontent.com") && !HostAllowed(""));
    Check("hosts: https only", HttpsHost("https://github.com/x") == "github.com" && HttpsHost("http://github.com/x").empty() &&
                                   HttpsHost("https://objects.githubusercontent.com:443/a") == "objects.githubusercontent.com");
}

void TestPaths() {
    Check("path: plain", SafeRelative("tsushimavr.asi") == L"tsushimavr.asi");
    Check("path: slashes", SafeRelative("TsushimaVR/LICENSE") == L"TsushimaVR\\LICENSE");
    Check("path: backslashes", SafeRelative("TsushimaVR\\manifest.txt") == L"TsushimaVR\\manifest.txt");
    Check("path: assets", SafeRelative("assets\\gadget_models.bin") == L"assets\\gadget_models.bin");
    for (const char* bad : {"", "..\\x.dll", "a\\..\\b", "C:\\Windows\\x.dll", "\\x.dll", "/x.dll", "x:y", "CON",
                            "nul.txt", "TsushimaVR\\a\\b\\c", "other\\x.dll", "a.", "x\\", "tsushimavr\\.\\a", " a",
                            "a*b", "a?b", "TsushimaVR\\\\a"}) {
        Check("path: refused", SafeRelative(bad).empty());
    }
    Check("path: the game's files", GameFile(L"GhostOfTsushima.exe") && GameFile(L"steam_api64.dll") &&
                                        !GameFile(L"tsushimavr.asi"));
}

void TestManifest() {
    Fixture f = MakeRelease("1");
    f.tag = "v0.1.0-alpha-rc2";
    const Manifest m = ParseManifest(ManifestText(f));
    Check("manifest: read", m.ok && m.commit == f.commit && m.tag == "v0.1.0-alpha-rc2" && m.files.size() == f.files.size());
    Check("manifest: paths", m.files.size() > 1 && m.files[0].path.find(L'/') == std::wstring::npos);
    Check("manifest: no commit", !ParseManifest("files (sha256):\n" + std::string(64, 'a') + "  x.dll\n").ok);
    Check("manifest: bad line", !ParseManifest("commit: " + f.commit + "\nfiles (sha256):\nnonsense\n").ok);
    Check("manifest: bad path", !ParseManifest("commit: " + f.commit + "\nfiles (sha256):\n" + std::string(64, 'a') + "  ..\\x.dll\n").ok);
    Check("manifest: a game file", !ParseManifest("commit: " + f.commit + "\nfiles (sha256):\n" + std::string(64, 'a') + "  GhostOfTsushima.exe\n").ok);
    Check("manifest: twice", !ParseManifest("commit: " + f.commit + "\nfiles (sha256):\n" + std::string(64, 'a') + "  x.dll\n" + std::string(64, 'b') + "  X.DLL\n").ok);
    Check("manifest: no files", !ParseManifest("commit: " + f.commit + "\n").ok);
    const Installed i = ParseInstalled(InstalledText({"v0.1.0-alpha-rc2", f.commit, "a.zip"}, "20261204-100000"));
    Check("installed.txt: round trip", i.tag == "v0.1.0-alpha-rc2" && i.commit == f.commit && i.asset == "a.zip");
    f.tag.clear();
    const std::string text = ManifestText(f);
    Check("local: installed.txt's tag for the same commit",
          ReadLocal(true, text, InstalledText({"v0.1.0-alpha-rc1", f.commit, ""}, "x")).tag == "v0.1.0-alpha-rc1");
    Check("local: not for another commit",
          ReadLocal(true, text, InstalledText({"v0.1.0-alpha-rc1", std::string(40, 'b'), ""}, "x")).tag.empty());
    Check("local: dev build", !ReadLocal(true, "", "").manifest && ReadLocal(true, "", "").mod);
}

void TestDecide() {
    Release latest;
    latest.tag = "v0.1.0-alpha-rc2";
    Local none;
    Check("decide: nothing on GitHub", Decide(none, nullptr, "") == UpdateState::NoRelease);
    Check("decide: not installed", Decide(none, &latest, "") == UpdateState::NotInstalled);
    Local dev;
    dev.mod = true;
    Check("decide: a development build", Decide(dev, &latest, "") == UpdateState::DevBuild);
    Local old;
    old.mod = old.manifest = true;
    old.tag = "v0.1.0-alpha-rc1";
    old.commit = std::string(40, 'a');
    Check("decide: an update", Decide(old, &latest, "") == UpdateState::Available);
    Local same = old;
    same.tag = latest.tag;
    Check("decide: up to date", Decide(same, &latest, "") == UpdateState::UpToDate);
    Local newer = old;
    newer.tag = "v0.2.0";
    Check("decide: never a downgrade", Decide(newer, &latest, "") == UpdateState::Newer);
    Local untagged = old;
    untagged.tag.clear();
    Check("decide: the same commit is up to date", Decide(untagged, &latest, old.commit) == UpdateState::UpToDate);
    Check("decide: another commit is unknown", Decide(untagged, &latest, std::string(40, 'c')) == UpdateState::Unknown);
    Check("offer: install", std::wstring(OfferLabel(UpdateState::NotInstalled, false)) == L"Install");
    Check("offer: update", std::wstring(OfferLabel(UpdateState::Available, false)) == L"Update");
    Check("offer: none when up to date or newer", OfferLabel(UpdateState::UpToDate, false)[0] == 0 &&
                                                      OfferLabel(UpdateState::Newer, false)[0] == 0 &&
                                                      OfferLabel(UpdateState::Failed, false)[0] == 0);
    Check("offer: a developer's build is left alone", OfferLabel(UpdateState::DevBuild, true)[0] == 0 &&
                                                          OfferLabel(UpdateState::DevBuild, false)[0] != 0);
    for (UpdateState s : {UpdateState::Checking, UpdateState::Failed, UpdateState::NoRelease, UpdateState::NotInstalled,
                          UpdateState::DevBuild, UpdateState::UpToDate, UpdateState::Available, UpdateState::Newer,
                          UpdateState::Unknown}) {
        Check("update line: says something", !UpdateLine(s, old, latest.tag, "offline").empty());
    }
    Check("update line: names both", UpdateLine(UpdateState::Available, old, latest.tag, "").find(L"rc1") != std::wstring::npos &&
                                         UpdateLine(UpdateState::Available, old, latest.tag, "").find(L"rc2") != std::wstring::npos);
}

void TestDeps() {
    Deps d;
    d.windowsMajor = 10;
    d.windowsBuild = 26100;
    d.gpu = true;
    d.gpuName = L"RTX";
    d.gameFound = true;
    d.build = 1;
    d.buildLabel = L"v1053.9.1110.1020";
    d.vigem = true;
    d.runtimes = 1;
    d.freeBytes = 10ull << 30;
    d.neededBytes = NeededBytes(2354527);
    Check("deps: all there", !DepsBlock(DependencyCheck(d)));
    Deps x = d;
    x.windowsMajor = 6;
    Check("deps: old Windows blocks", DepsBlock(DependencyCheck(x)));
    x = d;
    x.gameFound = false;
    Check("deps: no game blocks", DepsBlock(DependencyCheck(x)));
    x = d;
    x.gameRunning = true;
    Check("deps: a running game blocks", DepsBlock(DependencyCheck(x)));
    x = d;
    x.freeBytes = 1 << 20;
    Check("deps: no space blocks", DepsBlock(DependencyCheck(x)));
    x = d;
    x.build = 2;
    x.vigem = false;
    x.runtimes = 0;
    x.gpu = false;
    x.writable = false;
    const auto warn = DependencyCheck(x);
    int warnings = 0;
    for (const DepItem& i : warn) warnings += i.level == DepLevel::Warn ? 1 : 0;
    Check("deps: these only warn (no ViGEmBus is not one: no driver needed since 2026-12-15)",
          !DepsBlock(warn) && warnings == 4);
    bool busOk = false;
    for (const DepItem& i : warn) busOk = busOk || (i.level == DepLevel::Ok && i.text.find(L"driver") != std::wstring::npos);
    Check("deps: no gamepad driver needed", busOk);
    Check("deps: needed bytes", NeededBytes(10 << 20) > (60ull << 20));
}

void TestCheckAndDownload() {
    const Fixture f = MakeRelease("2");
    const std::string zip = ZipOf(f);
    const std::string sha = archive::Sha256Hex(zip);
    FakeHttp http;
    MemoryLog log;
    http.answers["api.github.com" + ReleasesPath()] =
        "[" + ReleaseJson("v0.1.0-alpha-rc2", true, false, "TsushimaVR-alpha-v0.1.0-rc2.zip", static_cast<long long>(zip.size()), "sha256:" + sha) +
        "," + ReleaseJson("v0.1.0-alpha-rc1", true, false, "TsushimaVR-alpha-v0.1.0-rc1.zip", 100, "sha256:" + kSha) + "]";
    http.answers["github.com/endynamoo/tsushimavr/releases/download/v0.1.0-alpha-rc2/TsushimaVR-alpha-v0.1.0-rc2.zip"] = zip;
    http.answers["api.github.com" + CommitPath("v0.1.0-alpha-rc2")] = f.commit + "\n";

    Local old;
    old.mod = old.manifest = true;
    old.tag = "v0.1.0-alpha-rc1";
    old.commit = std::string(40, 'a');
    CheckResult r = CheckForUpdate(http, log, old);
    Check("check: an update", r.ok && r.hasLatest && r.state == UpdateState::Available && r.latest.tag == "v0.1.0-alpha-rc2");
    Check("check: one request", http.asked.size() == 1);
    Local untagged = old;
    untagged.tag.clear();
    untagged.commit = f.commit;
    r = CheckForUpdate(http, log, untagged);
    Check("check: the tag's commit for an untagged release", r.state == UpdateState::UpToDate && r.latestCommit == f.commit);
    FakeHttp offline;
    r = CheckForUpdate(offline, log, old);
    Check("check: offline fails softly", !r.ok && r.state == UpdateState::Failed && !r.error.empty());

    r = CheckForUpdate(http, log, old);
    std::string got, error;
    Check("download: verified", DownloadRelease(http, log, r.latest, &got, &error) && got == zip);
    Check("download: from github.com", http.asked.back().rfind("github.com/endynamoo/tsushimavr/releases/download/", 0) == 0);
    Release wrong = r.latest;
    wrong.zip.sha256 = kSha;
    Check("download: a wrong hash is refused", !DownloadRelease(http, log, wrong, &got, &error));
    wrong = r.latest;
    wrong.zip.size += 1;
    Check("download: a wrong size is refused", !DownloadRelease(http, log, wrong, &got, &error));
    wrong = r.latest;
    wrong.zip.sha256.clear();
    Check("download: no hash, no download", !DownloadRelease(http, log, wrong, &got, &error));
    Check("check: logged", log.Has("update check") && log.Has("matches the release"));
}

void TestFreshInstall() {
    FakeFiles fs = EmptyGame();
    MemoryLog log;
    Fixture f = MakeRelease("2");
    f.deflateAsi = true;  // one file deflated, as Compress-Archive does
    f.files["assets\\big.txt"] = DynamicText();
    const std::string zip = ZipOf(f);
    Request req = RequestFor("20261204-100000");
    req.expectSha256 = archive::Sha256Hex(zip);
    const Result r = InstallZip(fs, log, zip, req);
    Check("fresh: installed", r.ok && r.error.empty());
    Check("fresh: the files", fs.Get(kGame + L"tsushimavr.asi") == "ASI 2" && fs.Get(kGame + L"TsushimaVR.exe") == "EXE 2" &&
                                  fs.Get(kGame + L"TsushimaVR\\LICENSE") == "MIT" && fs.Get(kGame + L"assets\\big.txt") == DynamicText());
    Check("fresh: the manifest", ParseManifest(fs.Get(kGame + L"TsushimaVR\\manifest.txt")).commit == f.commit);
    Check("fresh: installed.txt", ParseInstalled(fs.Get(kGame + kInstalledPath)).tag == "v0.1.0-alpha-rc2");
    Check("fresh: nothing set aside, no backup", r.setAside == 0 && r.backup.empty() &&
                                                     fs.Folders(kGame + L"TsushimaVR\\").empty());
    Check("fresh: no staging left", !fs.Exists(kGame + kStagingDir));
    Check("fresh: the game untouched", fs.Get(kGame + L"GhostOfTsushima.exe") == "the game");
    Check("fresh: old install was nothing", r.oldInstall == "nothing" && !r.exeReplaced);
    Check("fresh: logged", log.Has("installed: tsushimavr.asi") && log.Has("install done"));
}

// An older install: a release (rc1, no tag in its manifest) with settings, development
// switches, a stale file from an older release, another mod's d3d12.dll... each case.
FakeFiles OldInstall(const Fixture& old) {
    FakeFiles fs = EmptyGame();
    for (const auto& [name, data] : old.files) fs.Put(kGame + WidenAscii(name), data);
    fs.Put(kGame + L"TsushimaVR\\manifest.txt", ManifestText(old));
    fs.Put(kGame + L"jin_body.obj", "old body");                 // from an older release
    fs.Put(kGame + L"camera_yaw.txt", "12");                     // a development switch
    fs.Put(kGame + L"real_hits.txt", "");                        // the player's settings
    fs.Put(kGame + L"more_attackers.txt", "8 8 0 1 8 3 6 4\n");
    fs.Put(kGame + L"tsushimavr_launcher.ini", "original.VSync=1\n");
    fs.Put(kGame + L"tsushimavr.log", "the last game's log");
    fs.Put(kGame + L"saves_not_ours.dat", "keep me");
    return fs;
}

void TestUpdateOverOldInstall() {
    Fixture old = MakeRelease("1");
    old.files["old_only.dll"] = "only in rc1";
    FakeFiles fs = OldInstall(old);
    MemoryLog log;
    Fixture f = MakeRelease("2");
    const std::string zip = ZipOf(f);
    Request req = RequestFor("20261204-110000");
    req.expectSha256 = archive::Sha256Hex(zip);
    // Pretend the fixture's d3d12.dll is the pinned loader: rename what the test calls pinned.
    // (The real pinned hash is checked in TestLoaders.)
    fs.Put(kGame + L"d3d12.dll", "the pinned ASI loader");
    const Result r = InstallZip(fs, log, zip, req);
    const std::wstring backup = kGame + L"TsushimaVR\\backup-20261204-110000\\";
    Check("update: installed", r.ok);
    Check("update: new files", fs.Get(kGame + L"tsushimavr.asi") == "ASI 2" && fs.Get(kGame + L"TsushimaVR.exe") == "EXE 2");
    Check("update: old ones in the dated backup", fs.Get(backup + L"tsushimavr.asi") == "ASI 1" &&
                                                      fs.Get(backup + L"TsushimaVR.exe") == "EXE 1" &&
                                                      fs.Get(backup + L"TsushimaVR\\manifest.txt").find("commit: ") != std::string::npos);
    Check("update: a file only the old manifest had goes", !fs.Exists(kGame + L"old_only.dll") &&
                                                               fs.Get(backup + L"old_only.dll") == "only in rc1");
    Check("update: an older release's file goes", !fs.Exists(kGame + L"jin_body.obj") && fs.Get(backup + L"jin_body.obj") == "old body");
    Check("update: a development switch goes", !fs.Exists(kGame + L"camera_yaw.txt") && fs.Get(backup + L"camera_yaw.txt") == "12");
    Check("update: the settings stay", fs.Get(kGame + L"real_hits.txt").empty() && fs.Exists(kGame + L"real_hits.txt") &&
                                           fs.Get(kGame + L"more_attackers.txt") == "8 8 0 1 8 3 6 4\n" &&
                                           fs.Get(kGame + L"tsushimavr_launcher.ini") == "original.VSync=1\n");
    Check("update: logs and other files stay", fs.Get(kGame + L"tsushimavr.log") == "the last game's log" &&
                                                   fs.Get(kGame + L"saves_not_ours.dat") == "keep me");
    Check("update: the game stays", fs.Get(kGame + L"GhostOfTsushima.exe") == "the game" && fs.Get(kGame + L"steam_api64.dll") == "steam");
    Check("update: the launcher was replaced", r.exeReplaced && r.backup == backup && r.oldInstall.rfind("commit ", 0) == 0);
    Check("update: ../ in a list is ignored", !log.Has("evil"));
    Check("update: every file logged", log.Has("set aside: jin_body.obj") && log.Has("set aside: tsushimavr.asi") &&
                                           log.Has("installed: TsushimaVR.exe") && log.Has("old: camera_yaw.txt"));
    Check("update: installed.txt", ParseInstalled(fs.Get(kGame + kInstalledPath)).commit == f.commit);
    // The update check now sees it as current.
    const Local local = ReadLocal(true, fs.Get(kGame + kManifestPath), fs.Get(kGame + kInstalledPath));
    Release latest;
    latest.tag = "v0.1.0-alpha-rc2";
    Check("update: then up to date", Decide(local, &latest, "") == UpdateState::UpToDate);
}

void TestLoaders() {
    // Another mod's d3d12.dll (not the pinned loader, not the release's): left, with a warning.
    Fixture old = MakeRelease("1");
    FakeFiles fs = OldInstall(old);
    fs.Put(kGame + L"d3d12.dll", "ReShade");
    fs.Put(kGame + L"dinput8.dll", "another mod's dinput8");
    MemoryLog log;
    const Fixture f = MakeRelease("2");
    const std::string zip = ZipOf(f);
    Result r = InstallZip(fs, log, zip, RequestFor("20261204-120000"));
    Check("loader: installed", r.ok);
    Check("loader: another d3d12.dll is left", fs.Get(kGame + L"d3d12.dll") == "ReShade");
    Check("loader: and warned about", r.warnings.size() >= 1 && r.warnings[0].find("d3d12.dll") != std::string::npos);
    Check("loader: another dinput8.dll is left", fs.Get(kGame + L"dinput8.dll") == "another mod's dinput8");

    // The pinned loader as dinput8.dll (an older setup): ours, so it is set aside (two loaders
    // would load the mod twice).
    FakeFiles fs2 = OldInstall(old);
    const std::string pinned = "pinned loader bytes";
    fs2.Put(kGame + L"dinput8.dll", pinned);
    // The real pinned hash cannot be made from test bytes, so check the rule directly too.
    Check("loader: the pinned hash", std::string(kLoaderSha256).size() == 64 && IsHex64(kLoaderSha256));
    MemoryLog log2;
    r = InstallZip(fs2, log2, zip, RequestFor("20261204-120001"));
    Check("loader: a dinput8.dll that is not pinned stays", r.ok && fs2.Get(kGame + L"dinput8.dll") == pinned);
    FakeFiles fs3 = OldInstall(old);
    fs3.Put(kGame + L"dinput8.dll", pinned);
    Request req = RequestFor("20261204-120002");
    req.loaderSha256 = archive::Sha256Hex(pinned);  // as if these bytes were the pinned loader
    MemoryLog log3;
    r = InstallZip(fs3, log3, zip, req);
    Check("loader: the pinned loader as dinput8.dll is set aside", r.ok && !fs3.Exists(kGame + L"dinput8.dll") &&
              fs3.Get(kGame + L"TsushimaVR\\backup-20261204-120002\\dinput8.dll") == pinned);
    Check("loader: and logged", log3.Has("set aside: dinput8.dll"));
    Check("loader: the names", LoaderName(L"D3D12.dll") && LoaderName(L"dinput8.dll") && !LoaderName(L"dxgi.dll"));
}

void TestRollback() {
    for (int failAt : {1, 3, 6, 12, 16}) {
        Fixture old = MakeRelease("1");
        FakeFiles fs = OldInstall(old);
        const auto before = fs.Snapshot();
        MemoryLog log;
        const Fixture f = MakeRelease("2");
        const std::string zip = ZipOf(f);
        fs.failMoveAt = failAt;
        const Result r = InstallZip(fs, log, zip, RequestFor("20261204-130000"));
        Check("rollback: it failed", !r.ok && !r.error.empty());
        Check("rollback: the folder is as it was", fs.Snapshot() == before);
        Check("rollback: no backup or staging left", !fs.Exists(kGame + L"TsushimaVR\\backup-20261204-130000\\") &&
                                                          !fs.Exists(kGame + kStagingDir));
        Check("rollback: logged", log.Has("rolling back"));
    }
    // A file that cannot be moved aside (open in another program).
    Fixture old = MakeRelease("1");
    FakeFiles fs = OldInstall(old);
    fs.locked.insert(LowerW(kGame + L"tsushimavr.asi"));
    const auto before = fs.Snapshot();
    MemoryLog log;
    const Result r = InstallZip(fs, log, ZipOf(MakeRelease("2")), RequestFor("20261204-130001"));
    Check("rollback: a locked file", !r.ok && fs.Snapshot() == before && r.error.find("tsushimavr.asi") != std::string::npos);
}

void TestRefused() {
    struct Case {
        const char* name;
        Fixture f;
        std::string expect;
        bool wrongSha = false;
        bool noManifest = false;
    };
    std::vector<Case> cases;
    {
        Case c{"refused: a wrong zip hash", MakeRelease("2")};
        c.wrongSha = true;
        cases.push_back(c);
    }
    {
        Case c{"refused: a file the manifest does not list", MakeRelease("2")};
        c.f.extraZipName = "extra.dll";
        cases.push_back(c);
    }
    {
        Case c{"refused: a file the manifest lists that the zip lacks", MakeRelease("2")};
        c.f.missingFromZip = "TsushimaVR-INSTALL.md";
        cases.push_back(c);
    }
    {
        Case c{"refused: the manifest lists the launcher but the zip lacks it", MakeRelease("2")};
        c.f.missingFromZip = "TsushimaVR.exe";
        cases.push_back(c);
    }
    {
        Case c{"refused: a file that does not match the manifest", MakeRelease("2")};
        c.f.badHashFor = "tsushimavr.asi";
        cases.push_back(c);
    }
    {
        Case c{"refused: a path out of the folder", MakeRelease("2")};
        c.f.extraZipName = "..\\..\\Windows\\evil.dll";
        cases.push_back(c);
    }
    {
        Case c{"refused: the game's exe", MakeRelease("2")};
        c.f.files["GhostOfTsushima.exe"] = "not the game";
        cases.push_back(c);
    }
    {
        Case c{"refused: not a TsushimaVR release", MakeRelease("2")};
        c.f.files.erase("tsushimavr.asi");
        cases.push_back(c);
    }
    {
        Case c{"refused: no manifest", MakeRelease("2")};
        c.noManifest = true;
        cases.push_back(c);
    }
    for (const Case& c : cases) {
        Fixture old = MakeRelease("1");
        FakeFiles fs = OldInstall(old);
        const auto before = fs.Snapshot();
        MemoryLog log;
        std::string zip;
        if (c.noManifest) {
            std::vector<ZipItem> items;
            for (const auto& [n, d] : c.f.files) items.push_back({n, d});
            zip = MakeZip(items);
        } else {
            zip = ZipOf(c.f);
        }
        Request req = RequestFor("20261204-140000");
        req.expectSha256 = c.wrongSha ? kSha : archive::Sha256Hex(zip);
        const int writesBefore = fs.writes;
        const Result r = InstallZip(fs, log, zip, req);
        Check(c.name, !r.ok && !r.error.empty());
        Check("refused: nothing written", fs.writes == writesBefore && fs.Snapshot() == before);
    }
    FakeFiles noGame;
    noGame.MakeDirs(kGame);
    MemoryLog log;
    Check("refused: not a game folder", !InstallZip(noGame, log, ZipOf(MakeRelease("2")), RequestFor("x")).ok);
    FakeFiles fs = EmptyGame();
    Check("refused: no stamp", !InstallZip(fs, log, ZipOf(MakeRelease("2")), RequestFor("")).ok);
    Check("refused: not a zip", !InstallZip(fs, log, "junk", RequestFor("20261204-140001")).ok);
}

void TestAutoUpdate() {
    // The tick's line in tsushimavr_launcher.ini: off by default, and it round-trips.
    bool on = true;
    Check("auto: off line", AutoUpdateLine(false) == "auto_update=0\n" && AutoUpdateFromLine(AutoUpdateLine(false), &on) && !on);
    Check("auto: on line", AutoUpdateFromLine(AutoUpdateLine(true), &on) && on);
    on = false;
    Check("auto: CR LF", AutoUpdateFromLine("auto_update=1\r\n", &on) && on);
    Check("auto: other lines are not it", !AutoUpdateFromLine("skip_launcher=1", &on) && !AutoUpdateFromLine("auto_updates=1", &on));
    on = true;
    Check("auto: junk is off", AutoUpdateFromLine("auto_update=yes", &on) && !on);

    // The decision.
    AutoInput go;
    go.ticked = true;
    go.state = UpdateState::Available;
    Check("auto: ticked, newer, idle: install", DecideAuto(go) == AutoWhy::Install);
    AutoInput x = go;
    x.ticked = false;
    Check("auto: not ticked", DecideAuto(x) == AutoWhy::Off);
    for (UpdateState s : {UpdateState::UpToDate, UpdateState::Newer, UpdateState::NotInstalled, UpdateState::DevBuild,
                          UpdateState::Unknown, UpdateState::Failed, UpdateState::Checking, UpdateState::NoRelease}) {
        x = go;
        x.state = s;
        Check("auto: only Available installs", DecideAuto(x) == AutoWhy::NoUpdate);
    }
    x = go;
    x.dev = true;
    Check("auto: never over a dev setup", DecideAuto(x) == AutoWhy::DevFolder && !AutoNote(AutoWhy::DevFolder, "v1.0.0").empty());
    x = go;
    x.gameRunning = true;
    Check("auto: not while the game runs", DecideAuto(x) == AutoWhy::GameRunning);
    x = go;
    x.counting = true;
    Check("auto: not during the countdown", DecideAuto(x) == AutoWhy::Counting);
    x = go;
    x.installing = true;
    Check("auto: not during an install", DecideAuto(x) == AutoWhy::Busy);
    x = go;
    x.triedThisTag = true;
    Check("auto: once a release a run", DecideAuto(x) == AutoWhy::Busy);
    x = go;
    x.writable = false;
    Check("auto: never asks for administrator rights", DecideAuto(x) == AutoWhy::NeedsAdmin);

    // No downgrade, no same version, no unknown installed version.
    Check("auto: newer rc", NotNewerError("v0.1.0-alpha-rc2", "v0.1.0-alpha-rc3").empty());
    Check("auto: final after rc", NotNewerError("v0.1.0-alpha-rc2", "v0.1.0-alpha").empty());
    Check("auto: rc10 after rc9", NotNewerError("v0.1.0-alpha-rc9", "v0.1.0-alpha-rc10").empty());
    Check("auto: same refused", !NotNewerError("v0.1.0-alpha-rc2", "v0.1.0-alpha-rc2").empty());
    Check("auto: older refused", !NotNewerError("v0.1.0-alpha-rc3", "v0.1.0-alpha-rc2").empty());
    Check("auto: older minor refused", !NotNewerError("v0.2.0-alpha", "v0.1.9").empty());
    Check("auto: unknown installed refused", !NotNewerError("", "v0.1.0-alpha-rc3").empty());
    Check("auto: a release tag not a version refused", !NotNewerError("v0.1.0", "latest").empty());

    // The installer refuses it too, with onlyNewer, before writing anything.
    const auto attempt = [](const std::string& installedTag, const std::string& releaseTag, const std::string& manifestTag,
                            bool* untouched) {
        Fixture old = MakeRelease("1");
        old.tag = installedTag;
        FakeFiles fs = OldInstall(old);
        const auto before = fs.Snapshot();
        Fixture f = MakeRelease("2");
        f.tag = manifestTag;
        const std::string zip = ZipOf(f);
        Request req = RequestFor("20261204-150000");
        req.tag = releaseTag;
        req.expectSha256 = archive::Sha256Hex(zip);
        req.onlyNewer = true;
        MemoryLog log;
        fs.Put(kGame + L"d3d12.dll", "the pinned ASI loader");
        const auto afterLoader = fs.Snapshot();
        const Result r = InstallZip(fs, log, zip, req);
        *untouched = fs.Snapshot() == afterLoader;
        (void)before;
        return r.ok;
    };
    bool untouched = false;
    Check("auto: install refuses a downgrade", !attempt("v0.1.0-alpha-rc3", "v0.1.0-alpha-rc2", "", &untouched) && untouched);
    Check("auto: install refuses the same version", !attempt("v0.1.0-alpha-rc2", "v0.1.0-alpha-rc2", "", &untouched) && untouched);
    Check("auto: install refuses a manifest of another tag",
          !attempt("v0.1.0-alpha-rc1", "v0.1.0-alpha-rc3", "v0.1.0-alpha-rc0", &untouched) && untouched);
    Check("auto: install refuses over an unknown version", !attempt("", "v0.1.0-alpha-rc3", "", &untouched) && untouched);
    Check("auto: install takes a newer one", attempt("v0.1.0-alpha-rc1", "v0.1.0-alpha-rc2", "v0.1.0-alpha-rc2", &untouched));

    // The self-update's names and its argument.
    const auto left = SelfUpdateLeftovers(L"D:\\Games\\Ghost\\");
    Check("auto: leftovers", left.size() == 2 && left[0] == L"D:\\Games\\Ghost\\TsushimaVR.exe.old" &&
                                 left[1] == L"D:\\Games\\Ghost\\TsushimaVR.exe.new");
    Check("auto: --updated tag", UpdatedTag({L"TsushimaVR.exe", L"--updated", L"v0.1.0-alpha-rc3"}) == "v0.1.0-alpha-rc3");
    Check("auto: --updated junk", UpdatedTag({L"x", L"--updated", L"..\\evil"}).empty() &&
                                      UpdatedTag({L"x", L"--updated", L"v1.0.0 <b>"}).empty() &&
                                      UpdatedTag({L"x", L"--updated"}).empty() && UpdatedTag({L"x"}).empty());
    // The exe the restart starts is the one the manifest names.
    Fixture f = MakeRelease("3");
    const Manifest m = ParseManifest(ManifestText(f));
    Check("auto: the manifest's launcher hash", ManifestSha(m, L"tsushimavr.exe") == archive::Sha256Hex("EXE 3") &&
                                                    ManifestSha(m, L"nope.exe").empty());
}

void TestKeepAndBackups() {
    // A release that would carry a settings file: the player's is not written.
    FakeFiles fs = EmptyGame();
    fs.Put(kGame + L"real_hits.txt", "mine");
    Fixture f = MakeRelease("2");
    f.files["real_hits.txt"] = "release's";
    MemoryLog log;
    Result r = InstallZip(fs, log, ZipOf(f), RequestFor("20261204-150000"));
    Check("keep: the player's file stays", r.ok && fs.Get(kGame + L"real_hits.txt") == "mine");
    // Three updates: the two newest backups stay.
    for (int n = 3; n <= 5; ++n) {
        r = InstallZip(fs, log, ZipOf(MakeRelease(std::to_string(n))), RequestFor("20261204-15000" + std::to_string(n)));
        Check("backups: each update", r.ok && !r.backup.empty());
    }
    const auto folders = fs.Folders(kGame + L"TsushimaVR\\");
    Check("backups: the newest two stay", folders.size() == 2 && folders[0] == L"backup-20261204-150004" &&
                                              folders[1] == L"backup-20261204-150005");
    Check("backups: the last holds the previous version", fs.Get(kGame + L"TsushimaVR\\backup-20261204-150005\\tsushimavr.asi") == "ASI 4");
    // A backup that cannot be removed (the running launcher in it) does not fail the update.
    fs.locked.insert(LowerW(kGame + L"TsushimaVR\\backup-20261204-150004\\TsushimaVR.exe"));
    r = InstallZip(fs, log, ZipOf(MakeRelease("6")), RequestFor("20261204-150006"));
    Check("backups: a locked old backup is fine", r.ok && log.Has("could not remove old backup"));
}

void TestRealZip(const char* path) {
    std::ifstream in(path, std::ios::binary);
    const std::string zip((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Check("real zip: read", zip.size() > 1000);
    FakeFiles fs = EmptyGame();
    MemoryLog log;
    const Result r = InstallZip(fs, log, zip, RequestFor("20261204-160000"));
    Check("real zip: installs", r.ok);
    if (!r.ok) std::printf("  %s\n", r.error.c_str());
    Check("real zip: has its commit", r.commit.size() == 40);
    std::string loader;
    fs.Read(kGame + L"d3d12.dll", &loader);
    Check("real zip: the pinned loader", archive::Sha256Hex(loader) == kLoaderSha256);
    std::printf("real zip: %s, commit %s, %zu files\n", path, r.commit.c_str(), r.installed);
}

#ifdef TSUSHIMAVR_SOURCE_DIR
void TestSource() {
    std::ifstream in(std::string(TSUSHIMAVR_SOURCE_DIR) + "/tools/uninstall.ps1", std::ios::binary);
    const std::string u((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Check("source: uninstall found", u.size() > 1000);
    Check("source: uninstall removes installed.txt", u.find("'installed.txt'") != std::string::npos);
    Check("source: and the staging and backup folders", u.find("'update'") != std::string::npos &&
                                                             u.find("backup-*") != std::string::npos);
    for (const std::wstring& f : KnownOldFiles()) {
        const std::string name = Narrow(f.substr(f.find_last_of(L'\\') + 1));
        Check("source: uninstall removes the known old files", u.find("'" + name + "'") != std::string::npos);
    }
    std::ifstream r(std::string(TSUSHIMAVR_SOURCE_DIR) + "/tools/dev_release.ps1", std::ios::binary);
    const std::string d((std::istreambuf_iterator<char>(r)), std::istreambuf_iterator<char>());
    Check("source: dev_release pins the same loader", d.find(kLoaderSha256) != std::string::npos);
    Check("source: dev_release writes the tag", d.find("\"tag: $Tag\"") != std::string::npos);
    // The safe mode launcher ships in the zip, and the uninstall script removes it.
    Check("source: the safe mode launcher ships", d.find("'TsushimaVR-safe-mode.bat'") != std::string::npos &&
                                                      u.find("'TsushimaVR-safe-mode.bat'") != std::string::npos);
    std::ifstream b(std::string(TSUSHIMAVR_SOURCE_DIR) + "/tools/safe_mode.bat", std::ios::binary);
    const std::string bat((std::istreambuf_iterator<char>(b)), std::istreambuf_iterator<char>());
    Check("source: it opens the launcher with --safe", bat.find("TsushimaVR.exe\" --safe") != std::string::npos);
}
#endif

}  // namespace

int main(int argc, char** argv) {
    TestHashes();
    TestInflate();
    TestZip();
    TestJson();
    TestVersions();
    TestReleases();
    TestPaths();
    TestManifest();
    TestDecide();
    TestDeps();
    TestCheckAndDownload();
    TestFreshInstall();
    TestUpdateOverOldInstall();
    TestLoaders();
    TestRollback();
    TestRefused();
    TestKeepAndBackups();
    TestAutoUpdate();
#ifdef TSUSHIMAVR_SOURCE_DIR
    TestSource();
#endif
    if (argc > 1) TestRealZip(argv[1]);
    std::printf("installer: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
