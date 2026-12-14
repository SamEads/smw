#include "chromium.h"

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string_view>
#include <system_error>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace
{
    fs::path environmentDirectory(const char* name)
    {
        const char* value = std::getenv(name);
        return value && *value == '/' ? fs::path(value) : fs::path();
    }

    fs::path profileDirectory(int port, bool persistent)
    {
        std::error_code error;
        if (persistent)
        {
            fs::path base = environmentDirectory("XDG_DATA_HOME");
            if (base.empty())
            {
                base = environmentDirectory("HOME");
                if (base.empty())
                    return {};
                base /= ".local/share";
            }
            const std::string name = port == 8765 ? "chromium" : "chromium-" + std::to_string(port);
            const fs::path profile = base / "smw-editor" / name;
            fs::create_directories(profile.parent_path(), error);
            if (error || (mkdir(profile.c_str(), 0700) == -1 && errno != EEXIST))
                return {};
            return fs::is_directory(profile, error) ? profile : fs::path();
        }
        fs::path base = environmentDirectory("XDG_RUNTIME_DIR");
        if (base.empty())
            base = fs::temp_directory_path(error);
        if (error)
            return {};
        std::string pattern = (base / "smw-editor-XXXXXX").string();
        return mkdtemp(pattern.data()) ? fs::path(pattern) : fs::path();
    }
}

int runChromiumWindow(const std::string& url, int port, bool persistentProfile)
{
    const fs::path profile = profileDirectory(port, persistentProfile);
    if (profile.empty())
    {
        std::cerr << "Couldn't create the editor's Chromium profile.\n";
        return -1;
    }
    const std::string profileArg = "--user-data-dir=" + profile.string();
    const std::string appArg = "--app=" + url;
    const char* session = std::getenv("XDG_SESSION_TYPE");
    const char* waylandDisplay = std::getenv("WAYLAND_DISPLAY");
    const bool wayland = session ? std::string_view(session) == "wayland" : waylandDisplay && *waylandDisplay;
    const pid_t parent = getpid();
    const pid_t child = fork();
    if (child == 0)
    {
        // The editor serves this window. Close the window if its server dies,
        // including a parent exit between fork() and setting the death signal.
        if (prctl(PR_SET_PDEATHSIG, SIGTERM) == -1 || getppid() != parent)
            _exit(127);
        execl(SMW_EDITOR_CHROMIUM, SMW_EDITOR_CHROMIUM, profileArg.c_str(), appArg.c_str(),
              "--no-first-run", "--no-default-browser-check", "--disable-background-mode",
              "--window-size=1440,900", wayland ? "--ozone-platform=wayland" : nullptr,
              static_cast<char*>(nullptr));
        _exit(127);
    }
    int status = 0;
    pid_t waited = -1;
    if (child > 0)
    {
        do
        {
            waited = waitpid(child, &status, 0);
        } while (waited == -1 && errno == EINTR);
    }
    if (!persistentProfile)
    {
        std::error_code error;
        fs::remove_all(profile, error);
    }
    if (waited == child && child > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0)
        return 0;
    std::cerr << "The Chromium editor window exited unsuccessfully.\n";
    return -1;
}
