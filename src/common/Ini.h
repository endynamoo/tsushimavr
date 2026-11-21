#pragma once

#include <string>
#include <unordered_map>

namespace tsv {

// Minimal INI reader: [Section] Key=Value, ';' or '#' comments.
class Ini {
public:
    bool Load(const std::wstring& path);

    std::string GetString(const char* section, const char* key, const char* fallback = "") const;
    int GetInt(const char* section, const char* key, int fallback = 0) const;
    bool GetBool(const char* section, const char* key, bool fallback = false) const;

private:
    // section -> (key -> value), both lower-cased for lookup.
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> data_;
};

}  // namespace tsv
