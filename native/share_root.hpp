#pragma once

#include <string>

namespace ps5nm {

// This is an in-process routing prefix, never a kernel filesystem mount.
inline bool IsSafeShareRoot(const std::string& path) {
    if (path == "/hostapp") return true;
    if (path.size() < 7 || path.size() > 256 || path.compare(0, 6, "/data/") != 0 ||
        path.back() == '/') return false;
    const size_t first_end = path.find('/', 6);
    const std::string first = path.substr(6, first_end == std::string::npos ? first_end : first_end - 6);
    if (first == "homebrew" || first == "PS5NetworkMounting" || first == "pldmgr" ||
        first == "ps5upload" || first == "user" || first == "system") return false;
    size_t start = 6;
    while (start < path.size()) {
        const size_t end = path.find('/', start);
        const std::string segment = path.substr(start, end == std::string::npos ? end : end - start);
        if (segment.empty() || segment == "." || segment == "..") return false;
        for (unsigned char c : segment) {
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return false;
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return true;
}

}  // namespace ps5nm
