#include <cassert>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include "saved_settings.hpp"
#include "share_root.hpp"

int main() {
    assert(ps5nm::IsSafeShareRoot("/hostapp"));
    assert(ps5nm::IsSafeShareRoot("/data/roms/ps5"));
    assert(!ps5nm::IsSafeShareRoot("/data/homebrew/HBRW00001"));
    assert(!ps5nm::IsSafeShareRoot("/data/roms/../other"));
    assert(!ps5nm::IsSafeShareRoot("/system"));
    char dir[] = "/tmp/ps5nm-settings-XXXXXX";
    assert(mkdtemp(dir));
    assert(setenv("PS5NM_CONFIG_DIR", dir, 1) == 0);
    ps5nm::SavedSettings original{"smb", "192.168.0.5", 0, "12tb/roms", "user", "s3cret\"\\word"};
    std::string error;
    assert(ps5nm::SaveSettings(original, &error));
    struct stat st{};
    const std::string file = std::string(dir) + "/share.json";
    assert(stat(file.c_str(), &st) == 0 && (st.st_mode & 0077) == 0);
    ps5nm::SavedSettings loaded;
    assert(ps5nm::LoadSavedSettings(&loaded, &error));
    assert(loaded.protocol == original.protocol && loaded.host == original.host);
    assert(loaded.remote_path == original.remote_path && loaded.password == original.password);
    assert(loaded.mountpoint == "/hostapp");

    original.password = "updated";
    original.mountpoint = "/data/roms";
    assert(ps5nm::SaveSettings(original, &error));
    assert(ps5nm::LoadSavedSettings(&loaded, &error) && loaded.password == "updated" &&
           loaded.mountpoint == "/data/roms");
    assert(chmod(file.c_str(), 0644) == 0);
    error.clear();
    assert(!ps5nm::LoadSavedSettings(&loaded, &error) && !error.empty());
    assert(chmod(file.c_str(), 0600) == 0);

    assert(ps5nm::ForgetSavedSettings(&error));
    assert(!ps5nm::LoadSavedSettings(&loaded));
    assert(rmdir(dir) == 0);
    return 0;
}
