// Persistent share settings. Never include the password in status or log output.
#pragma once

#include <string>

namespace ps5nm {

struct SavedSettings {
    std::string protocol;
    std::string host;
    int port = 0;
    std::string remote_path;
    std::string username;
    std::string password;
    std::string mountpoint = "/hostapp";
};

bool LoadSavedSettings(SavedSettings* out, std::string* error = nullptr);
bool SaveSettings(const SavedSettings& settings, std::string* error = nullptr);
bool ForgetSavedSettings(std::string* error = nullptr);

}  // namespace ps5nm
