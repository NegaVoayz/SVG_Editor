#pragma once

#include <expected>
#include <string>

#include "Document.hh"
#include "Exhaustive.hh"
#include "Intent.hh"
#include "Outcome.hh"

// The narrow port between FileSystem's directory command and the operating system.
// Tests can replace it with a deterministic snapshot while the default implementation
// below uses std::filesystem.
struct DirectoryReader {
    using Read = std::expected<DirectoryView, std::string> (*)(void*);

    void* context = nullptr;
    Read read = nullptr;

    [[nodiscard]] std::expected<DirectoryView, std::string>
    read_current() const {
        return read(context);
    }
};

// FileSystem is the file/context path. Like Editor, it receives an already typed
// instruction and owns the lower-level work behind it: file bytes, XML/SVG syntax,
// remembered source paths, directory access, and context history baselines.
class FileSystem {
public:
private:
    struct FileCall {
        const void* intent;
        Outcome (*apply)(FileSystem&, const void*);
    };

public:
    explicit FileSystem(Document& document);
    FileSystem(Document& document, DirectoryReader directory);

    template<svg_editor::intent::FileIntent Intent>
    Outcome translate(const Intent& intent) {
        FileCall call{&intent, &invoke<Intent>};
        return translate_call(call);
    }

private:
    template<typename T>
    Outcome handle(const T&) {
        static_assert(always_false<T>,
                      "the FileSystem has no translation for this intent");
        return refused(Kind::Context, fault::InternalError{});
    }

    Outcome handle(const Init& intent);
    Outcome handle(const Read& intent);
    Outcome handle(const Save& intent);
    Outcome handle(const ListDirectory& intent);

    template<typename T>
    static Outcome invoke(FileSystem& files, const void* intent) {
        return files.handle(*static_cast<const T*>(intent));
    }

    Outcome translate_call(const FileCall& call);

    Document& document_;
    std::string source_path_;
    DirectoryReader directory_;
};
