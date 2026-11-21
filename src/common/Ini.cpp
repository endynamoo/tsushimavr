#include "common/Ini.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace tsv {
namespace {

std::string Lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string Trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

}  // namespace

bool Ini::Load(const std::wstring& path) {
    std::ifstream file(path);
    if (!file) {
        return false;
    }

    std::string section;
    std::string line;
    while (std::getline(file, line)) {
        if (line.size() > 3 && static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }
        line = Trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            section = Lower(Trim(line.substr(1, line.size() - 2)));
            continue;
        }
        const auto eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const auto key = Lower(Trim(line.substr(0, eq)));
        const auto value = Trim(line.substr(eq + 1));
        data_[section][key] = value;
    }
    return true;
}

std::string Ini::GetString(const char* section, const char* key, const char* fallback) const {
    const auto s = data_.find(Lower(section));
    if (s == data_.end()) {
        return fallback;
    }
    const auto k = s->second.find(Lower(key));
    return k == s->second.end() ? fallback : k->second;
}

int Ini::GetInt(const char* section, const char* key, int fallback) const {
    const auto value = GetString(section, key, "");
    if (value.empty()) {
        return fallback;
    }
    try {
        return std::stoi(value);
    } catch (...) {
        return fallback;
    }
}

bool Ini::GetBool(const char* section, const char* key, bool fallback) const {
    const auto value = Lower(GetString(section, key, ""));
    if (value.empty()) {
        return fallback;
    }
    return value == "1" || value == "true" || value == "yes" || value == "on";
}

}  // namespace tsv
