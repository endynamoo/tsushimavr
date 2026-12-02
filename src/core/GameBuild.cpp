#include "core/GameBuild.h"

#include <windows.h>
#include <bcrypt.h>

#include <cstdio>
#include <cstring>

#include "common/Log.h"
#include "core/ModSwitches.h"

namespace tsv::build {
namespace {

// The launcher checks the same build (ModSwitches.h).
constexpr const char* kPinnedLabel = modswitch::kPinnedLabel;
constexpr const char* kPinnedSha256 = modswitch::kPinnedSha256;
constexpr uint64_t kPinnedSize = modswitch::kPinnedSize;

Identity g_identity;
bool g_checked = false;
bool g_supported = false;

void Hex(const unsigned char* bytes, size_t count, char* out) {
    static const char* digits = "0123456789abcdef";
    for (size_t i = 0; i < count; ++i) {
        out[i * 2] = digits[bytes[i] >> 4];
        out[i * 2 + 1] = digits[bytes[i] & 0x0F];
    }
    out[count * 2] = '\0';
}

std::wstring ExePath() {
    wchar_t buffer[MAX_PATH * 4]{};
    const DWORD length = GetModuleFileNameW(nullptr, buffer, ARRAYSIZE(buffer));
    if (length == 0 || length >= ARRAYSIZE(buffer)) {
        return std::wstring();
    }
    return std::wstring(buffer, length);
}

bool HashFile(const std::wstring& path, std::string* hex) {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool ok = false;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                              nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0 ||
        BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) < 0) {
        goto done;
    }

    {
        unsigned char buffer[64 * 1024];
        for (;;) {
            DWORD read = 0;
            if (!ReadFile(file, buffer, sizeof(buffer), &read, nullptr)) {
                goto done;
            }
            if (read == 0) {
                break;
            }
            if (BCryptHashData(hash, buffer, read, 0) < 0) {
                goto done;
            }
        }
    }

    {
        unsigned char digest[32]{};
        if (BCryptFinishHash(hash, digest, sizeof(digest), 0) < 0) {
            goto done;
        }
        char text[65]{};
        Hex(digest, sizeof(digest), text);
        *hex = text;
        ok = true;
    }

done:
    if (hash) {
        BCryptDestroyHash(hash);
    }
    if (algorithm) {
        BCryptCloseAlgorithmProvider(algorithm, 0);
    }
    CloseHandle(file);
    return ok;
}

uint32_t PeTimestamp(const std::wstring& path) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return 0;
    }
    uint32_t timestamp = 0;
    IMAGE_DOS_HEADER dos{};
    DWORD read = 0;
    if (ReadFile(file, &dos, sizeof(dos), &read, nullptr) && read == sizeof(dos) &&
        dos.e_magic == IMAGE_DOS_SIGNATURE) {
        if (SetFilePointer(file, dos.e_lfanew, nullptr, FILE_BEGIN) !=
            INVALID_SET_FILE_POINTER) {
            IMAGE_NT_HEADERS32 nt{};
            if (ReadFile(file, &nt, sizeof(nt), &read, nullptr) && read >= 0x40 &&
                nt.Signature == IMAGE_NT_SIGNATURE) {
                timestamp = nt.FileHeader.TimeDateStamp;
            }
        }
    }
    CloseHandle(file);
    return timestamp;
}

}  // namespace

Identity Current() {
    Identity identity;
    identity.path = ExePath();
    if (identity.path.empty()) {
        return identity;
    }

    WIN32_FILE_ATTRIBUTE_DATA attributes{};
    if (GetFileAttributesExW(identity.path.c_str(), GetFileExInfoStandard, &attributes)) {
        identity.size = (static_cast<uint64_t>(attributes.nFileSizeHigh) << 32) |
                        attributes.nFileSizeLow;
    }
    identity.peTimestamp = PeTimestamp(identity.path);
    HashFile(identity.path, &identity.sha256);
    return identity;
}

const char* PinnedLabel() { return kPinnedLabel; }
const char* PinnedSha256() { return kPinnedSha256; }
uint64_t PinnedSize() { return kPinnedSize; }

bool IsPinned(const Identity& identity) {
    return !identity.sha256.empty() && identity.sha256 == kPinnedSha256;
}

bool Check() {
    if (g_checked) {
        return g_supported;
    }
    g_checked = true;
    g_identity = Current();
    g_supported = IsPinned(g_identity);

    if (g_identity.sha256.empty()) {
        Log("build: could not hash the game exe; game-memory features disabled");
        g_supported = false;
        return false;
    }

    Log("build: exe=%ls size=%llu ts=0x%08X sha256=%s pinned=%s supported=%d",
        g_identity.path.c_str(), static_cast<unsigned long long>(g_identity.size),
        g_identity.peTimestamp, g_identity.sha256.c_str(), kPinnedLabel,
        g_supported ? 1 : 0);
    if (!g_supported) {
        Log("build: UNSUPPORTED — expected %s; camera/guard/pattern hooks stay off, "
            "the game continues flat", kPinnedLabel);
    }
    return g_supported;
}

bool Supported() { return g_supported; }
const Identity& Loaded() { return g_identity; }

}  // namespace tsv::build
