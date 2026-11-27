#pragma once

#include <expected>
#include <memory>
#include <string>

#include "Document.hh"
#include "Intent.hh"
#include "Outcome.hh"

// The narrow port between FileSystem's directory command and the operating system.
// Tests can replace it with a deterministic snapshot while the default implementation
// below uses std::filesystem.
class DirectoryReader {
public:
    virtual ~DirectoryReader() = default;
    virtual std::expected<DirectoryView, std::string> read_current() = 0;
};

// FileSystem is the file/context path. Like Editor, it receives an already typed
// instruction and owns the lower-level work behind it: file bytes, XML/SVG syntax,
// remembered source paths, directory access, and context history baselines.
class FileSystem {
public:
    explicit FileSystem(Document& document);
    FileSystem(Document& document, DirectoryReader& directory);

    Outcome translate(const FileIntent& intent);

private:
    template<typename T>
    Outcome handle(const T&) {
        static_assert(false, "the FileSystem has no translation for this intent");
        return refused(Kind::Context, fault::InternalError{});
    }

    Document& document_;
    std::string source_path_;
    std::unique_ptr<DirectoryReader> owned_directory_;
    DirectoryReader& directory_;
};
