#pragma once

#include <filesystem>

#include "View.hh"

// The native adapter deliberately classifies only file types it can name. A target that
// cannot be inspected remains an ordinary "other" entry, which keeps a broken link from
// turning the whole listing into a failure.
inline DirectoryEntryKind classify_directory_status(
    const std::filesystem::file_status& status) {
    if (std::filesystem::is_directory(status)) {
        return DirectoryEntryKind::Directory;
    }
    if (std::filesystem::is_regular_file(status)) {
        return DirectoryEntryKind::File;
    }
    return DirectoryEntryKind::Other;
}
