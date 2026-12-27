#include "saved_settings.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

#include "json.hpp"
#include "share_root.hpp"

namespace ps5nm {
namespace {

constexpr size_t kMaxSettingsBytes = 8192;

std::string Directory() {
#ifdef PS5NM_HOST
    if (const char* test_dir = std::getenv("PS5NM_CONFIG_DIR")) return test_dir;
#endif
    return "/data/PS5NetworkMounting/private";
}

std::string File() { return Directory() + "/share.json"; }

void Fail(std::string* error, const char* message) {
    if (error) *error = message;
}

bool CheckDirectory(bool create, std::string* error) {
    const std::string dir = Directory();
    struct stat st{};
    if (lstat(dir.c_str(), &st) != 0) {
        if (errno == ENOENT && !create) return false;
        if (errno != ENOENT) {
            Fail(error, "Could not inspect the private settings folder.");
            return false;
        }
        if (mkdir(dir.c_str(), 0700) != 0 && errno != EEXIST) {
            Fail(error, "Could not create the private settings folder.");
            return false;
        }
        if (lstat(dir.c_str(), &st) != 0) {
            Fail(error, "Could not inspect the private settings folder.");
            return false;
        }
    }
    if (!S_ISDIR(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 0077) != 0) {
        Fail(error, "Private settings folder permissions are unsafe.");
        return false;
    }
    return true;
}

std::string Escape(const std::string& value) {
    std::string out = "\"";
    for (unsigned char c : value) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char hex[7];
                std::snprintf(hex, sizeof(hex), "\\u%04x", c);
                out += hex;
            } else out += static_cast<char>(c);
        }
    }
    return out + '"';
}

bool Valid(const SavedSettings& s) {
    return (s.protocol == "smb" || s.protocol == "nfs") &&
        !s.host.empty() && s.host.size() <= 253 &&
        s.host.find_first_of(" /\\\r\n\t") == std::string::npos &&
        s.port >= 0 && s.port <= 65535 &&
        !s.remote_path.empty() && s.remote_path.size() <= 1024 &&
        s.remote_path.find("..") == std::string::npos &&
        s.remote_path.find_first_of("?#\\\r\n") == std::string::npos &&
        (s.protocol != "nfs" || s.remote_path.front() == '/') &&
        (s.protocol != "smb" || s.remote_path.front() != '/') &&
        s.username.size() <= 1024 && s.password.size() <= 4096 &&
        IsSafeShareRoot(s.mountpoint);
}

}  // namespace

bool LoadSavedSettings(SavedSettings* out, std::string* error) {
    if (error) error->clear();
    if (!out || !CheckDirectory(false, error)) return false;
    const std::string file = File();
    int flags = O_RDONLY;
#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#endif
    const int fd = open(file.c_str(), flags);
    if (fd < 0) {
        if (errno != ENOENT) Fail(error, "Could not open saved settings.");
        return false;
    }
    struct stat st{};
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_uid != geteuid() ||
        (st.st_mode & 0077) != 0 || st.st_size <= 0 || st.st_size > static_cast<off_t>(kMaxSettingsBytes)) {
        close(fd);
        Fail(error, "Saved settings have unsafe permissions or invalid size.");
        return false;
    }
    std::string data(static_cast<size_t>(st.st_size), '\0');
    size_t done = 0;
    while (done < data.size()) {
        const ssize_t count = read(fd, &data[done], data.size() - done);
        if (count > 0) done += static_cast<size_t>(count);
        else if (count < 0 && errno == EINTR) continue;
        else break;
    }
    close(fd);
    JsonValue json;
    if (done != data.size() || !JsonValue::Parse(data, json) || !json.IsObject() ||
        (json.GetInt("version") != 1 && json.GetInt("version") != 2) ||
        !json.Has("port") || !json.Has("username") || !json.Has("password") ||
        (json.GetInt("version") == 2 && !json.Has("mountpoint"))) {
        Fail(error, "Saved settings are incomplete or malformed.");
        return false;
    }
    SavedSettings s;
    s.protocol = json.GetString("protocol");
    s.host = json.GetString("host");
    s.port = json.GetInt("port");
    s.remote_path = json.GetString("remote_path");
    s.username = json.GetString("username");
    s.password = json.GetString("password");
    if (json.GetInt("version") == 2) s.mountpoint = json.GetString("mountpoint");
    if (!Valid(s)) {
        Fail(error, "Saved settings contain invalid share details.");
        return false;
    }
    *out = std::move(s);
    return true;
}

bool SaveSettings(const SavedSettings& s, std::string* error) {
    if (error) error->clear();
    if (!Valid(s) || !CheckDirectory(true, error)) {
        if (!Valid(s)) Fail(error, "Share settings are invalid.");
        return false;
    }
    const std::string data = "{\"version\":2,\"protocol\":" + Escape(s.protocol) +
        ",\"host\":" + Escape(s.host) + ",\"port\":" + std::to_string(s.port) +
        ",\"remote_path\":" + Escape(s.remote_path) +
        ",\"username\":" + Escape(s.username) + ",\"password\":" + Escape(s.password) +
        ",\"mountpoint\":" + Escape(s.mountpoint) + "}\n";
    if (data.size() > kMaxSettingsBytes) {
        Fail(error, "Share settings are too large.");
        return false;
    }
    const std::string file = File();
    std::string pattern = file + ".XXXXXX";
    std::vector<char> temp(pattern.begin(), pattern.end());
    temp.push_back('\0');
    const int fd = mkstemp(temp.data());
    if (fd < 0) {
        Fail(error, "Could not create private settings file.");
        return false;
    }
    size_t done = 0;
    while (done < data.size()) {
        const ssize_t count = write(fd, data.data() + done, data.size() - done);
        if (count > 0) done += static_cast<size_t>(count);
        else if (count < 0 && errno == EINTR) continue;
        else break;
    }
    const bool flushed = done == data.size() && fchmod(fd, 0600) == 0 && fsync(fd) == 0;
    const bool closed = close(fd) == 0;
    if (!flushed || !closed || rename(temp.data(), file.c_str()) != 0) {
        (void)unlink(temp.data());
        Fail(error, "Could not write saved settings.");
        return false;
    }
    const int dir_fd = open(Directory().c_str(), O_RDONLY);
    if (dir_fd >= 0) { (void)fsync(dir_fd); close(dir_fd); }
    return true;
}

bool ForgetSavedSettings(std::string* error) {
    if (error) error->clear();
    if (!CheckDirectory(false, error)) return !error || error->empty();  // Already absent.
    if (unlink(File().c_str()) == 0 || errno == ENOENT) return true;
    Fail(error, "Could not remove saved settings.");
    return false;
}

}  // namespace ps5nm
