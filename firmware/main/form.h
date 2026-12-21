#pragma once
#include <string>

inline int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Reject broken escapes instead of silently turning an invalid password into an empty one.
inline bool field(const std::string& body, const char* name, std::string& value) {
    const std::string key = std::string(name) + "=";
    for (size_t pos = 0; pos < body.size();) {
        auto end = body.find('&', pos);
        if (end == std::string::npos) end = body.size();
        if (body.compare(pos, key.size(), key) == 0) {
            for (size_t i = pos + key.size(); i < end; ++i) {
                char c = body[i];
                if (c == '+') c = ' ';
                else if (c == '%') {
                    if (i + 2 >= end) return false;
                    int high = hexDigit(body[i + 1]), low = hexDigit(body[i + 2]);
                    if (high < 0 || low < 0) return false;
                    c = static_cast<char>(high * 16 + low);
                    i += 2;
                }
                if (!c) return false;
                value += c;
            }
            return true;
        }
        pos = end + 1;
    }
    return false;
}
