#include "filewatcher.h"

void FileWatcher::watch(const std::filesystem::path& path)
{
    entries.push_back(stat(path));
}

void FileWatcher::clear()
{
    entries.clear();
}

bool FileWatcher::changed()
{
    bool any = false;
    for (Entry& entry : entries)
    {
        Entry now = stat(entry.path);
        if (now.exists != entry.exists || now.time != entry.time)
        {
            entry = now;
            any = true;
        }
    }
    return any;
}

FileWatcher::Entry FileWatcher::stat(const std::filesystem::path& path)
{
    Entry entry;
    entry.path = path;
    std::error_code error;
    entry.time = std::filesystem::last_write_time(path, error);
    entry.exists = !error;
    if (error)
        entry.time = {};
    return entry;
}
