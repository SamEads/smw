#pragma once

#include <filesystem>
#include <vector>

// Polls files' modification times. changed() is true once per batch of edits
// (e.g. the level editor saving), not once per file.
class FileWatcher
{
public:
    void watch(const std::filesystem::path& path);
    void clear();

    // True if any watched file was modified, created or deleted since the
    // last call (or since it was added).
    bool changed();

private:
    struct Entry
    {
        std::filesystem::path path;
        std::filesystem::file_time_type time;
        bool exists = false;
    };

    std::vector<Entry> entries;

    static Entry stat(const std::filesystem::path& path);
};
