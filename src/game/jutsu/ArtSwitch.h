#pragma once

#include <cstdint>
#include <string>
#include <utility>

#include "core/SwitchFiles.h"

// An art's own switch file (gofu.txt), read again once a second: Changed says when its text (or
// whether it is there) is new, the first time included. One per file, for one thread (the XR
// thread's ReadJutsu).
namespace tsv::jutsu {

class ArtSwitch {
public:
    static constexpr uint64_t kEveryMs = 1000;

    bool Changed(const std::wstring& dir, const wchar_t* file, uint64_t now) {
        if (read_ && now - last_ < kEveryMs) return false;
        last_ = now;
        bool exists = false;
        std::string text = switches::SwitchText(dir, file, &exists);
        if (read_ && exists == exists_ && text == text_) return false;
        read_ = true;
        exists_ = exists;
        text_ = std::move(text);
        return true;
    }
    bool exists() const { return exists_; }
    const std::string& text() const { return text_; }

private:
    bool read_ = false, exists_ = false;
    uint64_t last_ = 0;
    std::string text_;
};

}  // namespace tsv::jutsu
