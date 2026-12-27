#include <cassert>
#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include "shortcut.hpp"

int main() {
    const char* base = std::getenv("PS5NM_HOME_BREW_DIR");
    assert(base && *base);
    const std::string root = std::string(base) + "/HBRW00001";
    const auto created = ps5nm::CreateHomeScreenShortcut("/bin/ls");
    assert(created.success);
    assert(access((root + "/sce_sys/param.json").c_str(), F_OK) == 0);

    std::ofstream extra(root + "/notes.txt");
    extra << "keep me";
    extra.close();
    const auto refused = ps5nm::RemoveHomeScreenShortcut();
    assert(!refused.success && refused.http_status == 409);
    assert(access((root + "/notes.txt").c_str(), F_OK) == 0);
    assert(unlink((root + "/notes.txt").c_str()) == 0);

    const auto removed = ps5nm::RemoveHomeScreenShortcut();
    assert(removed.success);
    assert(access(root.c_str(), F_OK) != 0);
    const auto missing = ps5nm::RemoveHomeScreenShortcut();
    assert(!missing.success && missing.http_status == 404);
    return 0;
}
