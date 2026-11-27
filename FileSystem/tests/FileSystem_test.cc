#include <cstdio>
#include <expected>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "Document.hh"
#include "DirectoryReader.hh"
#include "FileSystem.hh"
#include "SvgDocument.hh"

namespace {

int failures = 0;

void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

bool write_text(const std::filesystem::path& path, std::string_view text) {
    std::ofstream file{path, std::ios::binary | std::ios::trunc};
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    return file.good();
}

class FakeDirectoryReader final {
public:
    explicit FakeDirectoryReader(std::expected<DirectoryView, std::string> value)
        : value_(std::move(value)) {}

    std::expected<DirectoryView, std::string> read_current() {
        return value_;
    }

    static std::expected<DirectoryView, std::string> callback(void* context) {
        return static_cast<FakeDirectoryReader*>(context)->read_current();
    }

    operator DirectoryReader() {
        return DirectoryReader{this, &callback};
    }

private:
    std::expected<DirectoryView, std::string> value_;
};

const DirectoryView* directory_view_of(const Outcome& outcome) {
    const auto* view = std::get_if<View>(&outcome.result);
    return view == nullptr ? nullptr : std::get_if<DirectoryView>(view);
}

}  // namespace

#define CHECK(condition) check((condition), #condition, __LINE__)

namespace {

void check_directory_status_classification() {
    CHECK(classify_directory_status(
              std::filesystem::file_status{std::filesystem::file_type::directory}) ==
          DirectoryEntryKind::Directory);
    CHECK(classify_directory_status(
              std::filesystem::file_status{std::filesystem::file_type::regular}) ==
          DirectoryEntryKind::File);
    CHECK(classify_directory_status(
              std::filesystem::file_status{std::filesystem::file_type::character}) ==
          DirectoryEntryKind::Other);
    CHECK(classify_directory_status(
              std::filesystem::file_status{std::filesystem::file_type::not_found}) ==
          DirectoryEntryKind::Other);
}

void check_svg_serialization() {
    SvgNode root = SvgNode::element("svg");
    root.add_attribute("width", "10\"");

    SvgNode text = SvgNode::element("text");
    text.add_attribute("id", "label");
    text.add_child(SvgNode::text("a & < b"));
    root.add_child(std::move(text));

    SvgNode group = SvgNode::element("g");
    group.add_child(SvgNode::element("rect"));
    root.add_child(std::move(group));

    const std::string expected = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                                 "<svg width=\"10&quot;\">\n"
                                 "  <text id=\"label\">a &amp; &lt; b</text>\n"
                                 "  <g>\n"
                                 "    <rect/>\n"
                                 "  </g>\n"
                                 "</svg>";
    CHECK(file_system_detail::svg_document(root) == expected);
}

void check_fake_directory_listing() {
    Document document;
    FakeDirectoryReader fake_reader{DirectoryView{
        "C:/work",
        {{"z-last", DirectoryEntryKind::Other},
         {"beta.txt", DirectoryEntryKind::File},
         {"zeta", DirectoryEntryKind::Directory},
         {"alpha.txt", DirectoryEntryKind::File},
         {"alpha", DirectoryEntryKind::Directory}}}};
    FileSystem fake_files{document, fake_reader};
    const Outcome fake_listing = fake_files.translate(ListDirectory{});
    CHECK(fake_listing.ok());
    CHECK(fake_listing.kind == Kind::View);
    const auto* fake_view = directory_view_of(fake_listing);
    CHECK(fake_view != nullptr);
    if (fake_view != nullptr) {
        CHECK(fake_view->path == "C:/work");
        CHECK(fake_view->entries.size() == 5);
        CHECK(fake_view->entries[0].name == "alpha");
        CHECK(fake_view->entries[0].kind == DirectoryEntryKind::Directory);
        CHECK(fake_view->entries[1].name == "zeta");
        CHECK(fake_view->entries[1].kind == DirectoryEntryKind::Directory);
        CHECK(fake_view->entries[2].name == "alpha.txt");
        CHECK(fake_view->entries[2].kind == DirectoryEntryKind::File);
        CHECK(fake_view->entries[3].name == "beta.txt");
        CHECK(fake_view->entries[3].kind == DirectoryEntryKind::File);
        CHECK(fake_view->entries[4].name == "z-last");
        CHECK(fake_view->entries[4].kind == DirectoryEntryKind::Other);
    }
}

void check_empty_and_failed_directory_listings() {
    Document document;
    FakeDirectoryReader empty_reader{DirectoryView{"C:/empty", {}}};
    FileSystem empty_files{document, empty_reader};
    const Outcome empty_listing = empty_files.translate(ListDirectory{});
    const auto* empty_view = directory_view_of(empty_listing);
    CHECK(empty_view != nullptr);
    if (empty_view != nullptr) CHECK(empty_view->entries.empty());

    FakeDirectoryReader failing_reader{std::unexpected(std::string{"C:/denied"})};
    FileSystem failing_files{document, failing_reader};
    const Outcome failed_listing = failing_files.translate(ListDirectory{});
    CHECK(!failed_listing.ok());
    CHECK(std::holds_alternative<fault::CannotReadDirectory>(
        failed_listing.refusal()));
    if (std::holds_alternative<fault::CannotReadDirectory>(
            failed_listing.refusal())) {
        CHECK(std::get<fault::CannotReadDirectory>(failed_listing.refusal()).path ==
              "C:/denied");
    }
}

void check_read_and_save_lifecycle(const std::filesystem::path& source,
                                   const std::filesystem::path& explicit_target) {
    Document document;
    FileSystem file_system{document};
    CHECK(file_system.translate(Init{}).ok());
    const Outcome opened = file_system.translate(Read{source.string()});
    CHECK(opened.ok());
    CHECK(document.find("kept").has_value());
    CHECK(file_system.translate(Save{explicit_target.string()}).ok());
    CHECK(std::filesystem::exists(explicit_target));

    {
        Transaction edit = document.transaction();
        SVGNode element;
        element.identity_attr.id = "after-explicit-save";
        element.data = Container{ChildAttr{}, Container::Group{}};
        edit.append_child(document.root(), Node{std::move(element)});
        edit.commit();
    }
    CHECK(file_system.translate(Save{std::nullopt}).ok());
    {
        std::ifstream saved{source, std::ios::binary};
        const std::string bytes{std::istreambuf_iterator<char>{saved}, std::istreambuf_iterator<char>{}};
        CHECK(bytes.find("after-explicit-save") != std::string::npos);
    }

    const std::filesystem::path invalid =
        explicit_target.parent_path() / "invalid.svg";
    CHECK(write_text(invalid, "<svg>"));
    CHECK(!file_system.translate(Read{invalid.string()}).ok());
    CHECK(document.find("after-explicit-save").has_value());
    CHECK(file_system.translate(Save{std::nullopt}).ok());
}

void check_native_empty_listing(FileSystem& native_files,
                                const std::filesystem::path& native_empty,
                                const std::filesystem::path& previous_directory) {
    std::filesystem::current_path(native_empty);
    const Outcome native_empty_listing = native_files.translate(ListDirectory{});
    std::filesystem::current_path(previous_directory);
    const auto* native_empty_view = directory_view_of(native_empty_listing);
    CHECK(native_empty_view != nullptr);
    if (native_empty_view != nullptr) {
        CHECK(native_empty_view->entries.empty());
    }
}

void check_native_directory_listing(const std::filesystem::path& directory) {
    const std::filesystem::path native_directory = directory / "native-listing";
    const std::filesystem::path native_empty = directory / "native-empty";
    std::filesystem::create_directories(native_directory / "alpha");
    std::filesystem::create_directories(native_directory / "zeta");
    std::filesystem::create_directories(native_empty);
    CHECK(write_text(native_directory / ".hidden", "hidden"));
    CHECK(write_text(native_directory / "demo.svg", "<svg/>"));

    const std::filesystem::path previous_directory =
        std::filesystem::current_path();
    std::filesystem::current_path(native_directory);
    Document native_document;
    FileSystem native_files{native_document};
    const Outcome native_listing = native_files.translate(ListDirectory{});
    std::filesystem::current_path(previous_directory);
    CHECK(native_listing.ok());
    const auto* native_view = directory_view_of(native_listing);
    CHECK(native_view != nullptr);
    if (native_view != nullptr) {
        CHECK(native_view->path == native_directory.string());
        CHECK(native_view->entries.size() == 4);
        CHECK(native_view->entries[0].name == "alpha");
        CHECK(native_view->entries[0].kind == DirectoryEntryKind::Directory);
        CHECK(native_view->entries[1].name == "zeta");
        CHECK(native_view->entries[1].kind == DirectoryEntryKind::Directory);
        CHECK(native_view->entries[2].name == ".hidden");
        CHECK(native_view->entries[2].kind == DirectoryEntryKind::File);
        CHECK(native_view->entries[3].name == "demo.svg");
        CHECK(native_view->entries[3].kind == DirectoryEntryKind::File);
    }

    check_native_empty_listing(native_files, native_empty, previous_directory);
}

void check_initialization_guard() {
    Document document;
    FileSystem file_system{document};
    CHECK(file_system.translate(Init{}).ok());
    const Outcome no_source = file_system.translate(Save{std::nullopt});
    CHECK(!no_source.ok());
    CHECK(std::holds_alternative<fault::MissingSourcePath>(no_source.refusal()));
    CHECK(file_system.translate(Init{}).ok());
    CHECK(!file_system.translate(Save{std::nullopt}).ok());
}

}  // namespace

int main() {
    check_directory_status_classification();
    check_svg_serialization();
    check_fake_directory_listing();
    check_empty_and_failed_directory_listings();

    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "svg_editor_file_system";
    std::filesystem::create_directories(directory);
    const std::filesystem::path source = directory / "source.svg";
    const std::filesystem::path explicit_target = directory / "explicit.svg";
    CHECK(write_text(source, R"(<svg><g id="kept"/></svg>)"));

    check_read_and_save_lifecycle(source, explicit_target);
    check_native_directory_listing(directory);
    check_initialization_guard();
    return failures == 0 ? 0 : 1;
}
