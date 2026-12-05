#pragma once

// The Windows side of the installer (Installer.h): HTTPS through WinHTTP, the files through
// Win32, and the launcher's log. Only the launcher includes it; the rules are in Installer.h.

#include <windows.h>
#include <winhttp.h>

#include <mutex>
#include <string>
#include <vector>

#include "launcher/Installer.h"

namespace tsv::installer {

inline std::wstring WideUtf8(const std::string& text) {
    if (text.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size);
    return out;
}

inline std::string Utf8Of(const std::wstring& text) {
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

// --- The log ---------------------------------------------------------------------------------

// %LOCALAPPDATA%\TsushimaVR\launcher.log: there even when the game folder cannot be written,
// and kept after a failed install. Over 1 MB it starts again (the old one as launcher.old.log).
class FileLog : public Log {
public:
    static std::wstring DefaultPath() {
        wchar_t base[MAX_PATH]{};
        const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return {};
        const std::wstring dir = std::wstring(base) + L"\\TsushimaVR\\";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir + L"launcher.log";
    }

    explicit FileLog(std::wstring path = DefaultPath()) : path_(std::move(path)) {}
    const std::wstring& Path() const { return path_; }

    void Line(const std::string& text) override {
        if (path_.empty()) return;
        std::lock_guard<std::mutex> lock(mutex_);
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (GetFileAttributesExW(path_.c_str(), GetFileExInfoStandard, &data) && data.nFileSizeLow > (1u << 20)) {
            const std::wstring old = path_.substr(0, path_.size() - 4) + L".old.log";
            MoveFileExW(path_.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
        SYSTEMTIME t{};
        GetLocalTime(&t);
        char stamp[48];
        std::snprintf(stamp, sizeof(stamp), "%04u-%02u-%02u %02u:%02u:%02u [%lu] ", t.wYear, t.wMonth, t.wDay,
                      t.wHour, t.wMinute, t.wSecond, GetCurrentProcessId());
        const std::string line = stamp + text + "\r\n";
        HANDLE file = CreateFileW(path_.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                  OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return;
        DWORD written = 0;
        WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
        CloseHandle(file);
    }

private:
    std::wstring path_;
    std::mutex mutex_;
};

// --- HTTPS ------------------------------------------------------------------------------------

#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3 0x00002000
#endif

// GET over HTTPS only. Redirects are followed here (at most 5), and each new host must be
// one that HostAllowed accepts, before it is asked anything.
class WinHttp : public Http {
public:
    bool Get(const std::string& hostIn, const std::string& pathIn, const std::string& accept, size_t limit,
             std::string* body, std::string* error, void (*progress)(void*, size_t, size_t),
             void* context) override {
        body->clear();
        std::string host = hostIn, path = pathIn;
        HINTERNET session = WinHttpOpen(L"TsushimaVR-Launcher", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session) {
            session = WinHttpOpen(L"TsushimaVR-Launcher", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                                  WINHTTP_NO_PROXY_BYPASS, 0);
        }
        if (!session) return Fail(error, "the network could not be opened", GetLastError());
        WinHttpSetTimeouts(session, 15000, 15000, 30000, 60000);
        DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
        if (!WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols))) {
            protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
            WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
        }
        bool ok = false;
        for (int hop = 0; hop < 6; ++hop) {
            if (!HostAllowed(host)) {
                *error = "a redirect to " + host + ", which is not GitHub";
                break;
            }
            std::string location;
            int status = 0;
            ok = Once(session, host, path, accept, limit, body, error, progress, context, &status, &location);
            if (ok || status < 300 || status > 399) break;
            ok = false;
            const std::string next = HttpsHost(location);
            if (next.empty()) {
                *error = "a redirect that is not https";
                break;
            }
            host = next;
            const size_t slash = location.find('/', 8);
            path = slash == std::string::npos ? "/" : location.substr(slash);
            *error = "too many redirects";
        }
        WinHttpCloseHandle(session);
        if (!ok) body->clear();
        return ok;
    }

private:
    static bool Fail(std::string* error, const char* what, DWORD code) {
        char text[160];
        std::snprintf(text, sizeof(text), "%s (error %lu)", what, code);
        *error = text;
        return false;
    }

    // One request. False with `status` 3xx and `location` for a redirect.
    static bool Once(HINTERNET session, const std::string& host, const std::string& path, const std::string& accept,
                     size_t limit, std::string* body, std::string* error, void (*progress)(void*, size_t, size_t),
                     void* context, int* status, std::string* location) {
        HINTERNET connect = WinHttpConnect(session, WideUtf8(host).c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!connect) return Fail(error, "could not reach GitHub", GetLastError());
        HINTERNET request = WinHttpOpenRequest(connect, L"GET", WideUtf8(path).c_str(), nullptr, WINHTTP_NO_REFERER,
                                               WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        bool ok = false;
        if (!request) {
            Fail(error, "could not ask GitHub", GetLastError());
        } else {
            DWORD off = WINHTTP_DISABLE_REDIRECTS;
            WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof(off));
            std::wstring headers = L"Accept: " + WideUtf8(accept) + L"\r\n";
            if (host == kApiHost) headers += L"X-GitHub-Api-Version: 2022-11-28\r\n";
            if (!WinHttpSendRequest(request, headers.c_str(), static_cast<DWORD>(-1L), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
                !WinHttpReceiveResponse(request, nullptr)) {
                Fail(error, "no answer from GitHub (offline?)", GetLastError());
            } else {
                DWORD code = 0, size = sizeof(code);
                WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX, &code, &size, WINHTTP_NO_HEADER_INDEX);
                *status = static_cast<int>(code);
                if (code >= 300 && code <= 399) {
                    wchar_t where[4096]{};
                    DWORD bytes = sizeof(where);
                    if (WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, where, &bytes,
                                            WINHTTP_NO_HEADER_INDEX)) {
                        *location = Utf8Of(where);
                    }
                    *error = "a redirect without a place";
                } else if (code != 200) {
                    *error = code == 403 || code == 429 ? "GitHub's limit for checks was reached (try again in an hour)"
                                                         : "GitHub answered HTTP " + std::to_string(code);
                } else {
                    DWORD length = 0;
                    size = sizeof(length);
                    const bool known = WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                                           WINHTTP_HEADER_NAME_BY_INDEX, &length, &size,
                                                           WINHTTP_NO_HEADER_INDEX) != FALSE;
                    if (known && length > limit) {
                        *error = "the answer is larger than allowed";
                    } else {
                        ok = true;
                        std::vector<char> buffer(64 * 1024);
                        for (;;) {
                            DWORD read = 0;
                            if (!WinHttpReadData(request, buffer.data(), static_cast<DWORD>(buffer.size()), &read)) {
                                ok = Fail(error, "the download stopped", GetLastError());
                                break;
                            }
                            if (read == 0) break;
                            if (body->size() + read > limit) {
                                *error = "the answer is larger than allowed";
                                ok = false;
                                break;
                            }
                            body->append(buffer.data(), read);
                            if (progress) progress(context, body->size(), known ? length : 0);
                        }
                        if (ok && known && body->size() != length) {
                            *error = "the download was cut short";
                            ok = false;
                        }
                    }
                }
            }
            WinHttpCloseHandle(request);
        }
        WinHttpCloseHandle(connect);
        return ok;
    }
};

// --- Files --------------------------------------------------------------------------------------

class WinFiles : public Files {
public:
    bool Exists(const std::wstring& path) override { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

    bool Read(const std::wstring& path, std::string* data) override {
        data->clear();
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                  FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER size{};
        bool ok = GetFileSizeEx(file, &size) && size.QuadPart <= (256ll << 20);
        if (ok) {
            data->resize(static_cast<size_t>(size.QuadPart));
            size_t at = 0;
            while (ok && at < data->size()) {
                DWORD read = 0;
                const DWORD want = static_cast<DWORD>(std::min<size_t>(data->size() - at, 1u << 24));
                ok = ReadFile(file, data->data() + at, want, &read, nullptr) && read > 0;
                at += read;
            }
        }
        CloseHandle(file);
        if (!ok) data->clear();
        return ok;
    }

    bool Write(const std::wstring& path, const std::string& data) override {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        bool ok = data.empty() || (WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
                                   written == data.size());
        ok = FlushFileBuffers(file) && ok;
        CloseHandle(file);
        return ok;
    }

    bool MakeDirs(const std::wstring& dir) override {
        if (dir.empty()) return true;
        std::wstring d = dir;
        if (d.back() != L'\\') d += L'\\';
        // After the drive ("D:\") or the share ("\\server\share\").
        size_t start = 3;
        if (d.rfind(L"\\\\", 0) == 0) {
            start = d.find(L'\\', 2);
            start = start == std::wstring::npos ? d.size() : d.find(L'\\', start + 1);
            if (start == std::wstring::npos) return false;
        }
        for (size_t at = d.find(L'\\', start); at != std::wstring::npos; at = d.find(L'\\', at + 1)) {
            const std::wstring part = d.substr(0, at);
            if (!CreateDirectoryW(part.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
        }
        return true;
    }

    bool Move(const std::wstring& from, const std::wstring& to) override {
        return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
    }

    bool Remove(const std::wstring& path) override {
        const DWORD attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) return true;
        if (attributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(path.c_str(), attributes & ~FILE_ATTRIBUTE_READONLY);
        return DeleteFileW(path.c_str()) != 0;
    }

    // A link (junction) is removed itself, never followed.
    bool RemoveTree(const std::wstring& dir) override {
        std::wstring d = dir;
        if (!d.empty() && d.back() == L'\\') d.pop_back();
        const DWORD attributes = GetFileAttributesW(d.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) return true;
        if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) return Remove(d);
        if (attributes & FILE_ATTRIBUTE_REPARSE_POINT) return RemoveDirectoryW(d.c_str()) != 0;
        bool all = true;
        WIN32_FIND_DATAW found{};
        HANDLE find = FindFirstFileW((d + L"\\*").c_str(), &found);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                const std::wstring name = found.cFileName;
                if (name == L"." || name == L"..") continue;
                const std::wstring path = d + L"\\" + name;
                if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                    all = RemoveTree(path) && all;
                } else {
                    all = Remove(path) && all;
                }
            } while (FindNextFileW(find, &found));
            FindClose(find);
        }
        return all && RemoveDirectoryW(d.c_str()) != 0;
    }

    std::vector<std::wstring> Folders(const std::wstring& dir) override {
        std::vector<std::wstring> names;
        std::wstring d = dir;
        if (!d.empty() && d.back() != L'\\') d += L'\\';
        WIN32_FIND_DATAW found{};
        HANDLE find = FindFirstFileW((d + L"*").c_str(), &found);
        if (find == INVALID_HANDLE_VALUE) return names;
        do {
            const std::wstring name = found.cFileName;
            if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && name != L"." && name != L"..") names.push_back(name);
        } while (FindNextFileW(find, &found));
        FindClose(find);
        return names;
    }
};

}  // namespace tsv::installer
