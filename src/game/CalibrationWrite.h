#pragma once

#include <windows.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "game/AutoCalibrate.h"

// Writes what one calibration derived (AutoCalibrate.h Derive) into the game's folder: each
// file of the plan, copied aside first (<file>.before_calibration) unless the last calibration
// wrote it, and the record in calibration.ini. Shared by the mod (AutoCalibration.cpp, in the
// game) and the launcher (launcher/PreGameCalibration.cpp, before the game starts), so that
// both write the same files the same way. `log` gets one line at a time.
namespace tsv::autocal {

inline std::string ReadFileText(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    return file ? std::string((std::istreambuf_iterator<char>(file)),
                              std::istreambuf_iterator<char>())
                : std::string();
}

inline bool WriteFileText(const std::wstring& path, const std::string& text) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
    return static_cast<bool>(file);
}

inline std::string LocalTimeText() {
    SYSTEMTIME t{};
    GetLocalTime(&t);
    char text[32];
    std::snprintf(text, sizeof(text), "%04u-%02u-%02u %02u:%02u:%02u", t.wYear, t.wMonth, t.wDay,
                  t.wHour, t.wMinute, t.wSecond);
    return text;
}

// `dir` ends with a backslash. Returns how many of the plan's files were written.
template <typename LogLine>
int WriteCalibration(const std::wstring& dir, const Outcome& o, const JinBody& jin, LogLine log) {
    char line[320];
    const std::wstring recordPath = dir + kRecordFile;
    const std::string record = ReadFileText(recordPath);
    std::vector<Write> written;
    for (const Write& w : o.plan) {
        const std::wstring path = dir + w.file;
        const bool exists = GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
        const std::string current = exists ? ReadFileText(path) : std::string();
        const std::string name = Narrow(w.file);
        if (NeedsBackup(exists, current, LastWritten(record, w.file))) {
            const std::wstring backup = path + kBackupSuffix;
            if (!CopyFileW(path.c_str(), backup.c_str(), FALSE)) {
                std::snprintf(line, sizeof(line),
                              "calibrate: could not copy %s aside (error %lu): left as it is",
                              name.c_str(), GetLastError());
                log(line);
                continue;  // never overwrite what could not be kept
            }
            std::snprintf(line, sizeof(line), "calibrate: %s copied to %s%s first", name.c_str(),
                          name.c_str(), Narrow(kBackupSuffix).c_str());
            log(line);
        }
        if (WriteFileText(path, w.text)) {
            written.push_back(w);
        } else {
            std::snprintf(line, sizeof(line), "calibrate: could not write %s", name.c_str());
            log(line);
        }
    }
    const std::string when = LocalTimeText();
    WriteFileText(recordPath, RecordText(o.body, jin, o.reach, o.chaseKnown, o.chase, written,
                                         when.c_str()));
    const Body& b = o.body;
    if (std::isfinite(b.eyeHeightCm)) {
        std::snprintf(line, sizeof(line),
                      "calibrate: eye height %.1f cm (floor), span %.1f cm (about %.0f cm tall), "
                      "shoulders %.1f cm below and %.1f cm behind the eyes, eye distance %.1f mm",
                      b.eyeHeightCm, b.spanCm, b.heightCm, b.dropCm, b.backCm, b.ipdMm);
    } else {
        std::snprintf(line, sizeof(line),
                      "calibrate: no floor; span %.1f cm (about %.0f cm tall), shoulders %.1f cm "
                      "below and %.1f cm behind the eyes, eye distance %.1f mm",
                      b.spanCm, b.heightCm, b.dropCm, b.backCm, b.ipdMm);
    }
    log(line);
    std::snprintf(line, sizeof(line),
                  "calibrate: Jin %s: shoulders %.1f cm each side, arm %.1f cm, %.1f below and "
                  "%.1f behind his eyes; reach scale %.2f",
                  jin.live ? "live" : "estimate", jin.shoulderHalfCm, jin.armCm, jin.dropCm,
                  jin.backCm, o.reach);
    log(line);
    if (o.chaseKnown) {
        std::snprintf(line, sizeof(line),
                      "calibrate: chase camera to his head %.0f forward, %.0f left, %.0f up (cm)",
                      o.chase.forward, o.chase.left, o.chase.up);
    } else {
        std::snprintf(line, sizeof(line),
                      "calibrate: Jin was not read: the head anchor's files are left as they are");
    }
    log(line);
    std::snprintf(line, sizeof(line), "calibrate: wrote %d of %d files, record in calibration.ini",
                  static_cast<int>(written.size()), static_cast<int>(o.plan.size()));
    log(line);
    return static_cast<int>(written.size());
}

}  // namespace tsv::autocal
