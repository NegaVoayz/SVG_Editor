#include "FileSystem.hh"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "Event.hh"
#include "DirectoryReader.hh"
#include "ParsedSvg.hh"
#include "Refusal.hh"
#include "SvgDocument.hh"
#include "SvgReader.hh"
#include "SvgWriter.hh"
#include "TinyXml2Adapter.hh"

namespace {

const SVGNode* element_of(const Node& payload) {
    return std::get_if<SVGNode>(&payload);
}

const Container* container_of(const SVGNode& element) {
    return std::get_if<Container>(&element.data);
}

std::optional<Container::SVG> canvas_of_element(const SVGNode& element) {
    const Container* container = container_of(element);
    if (container == nullptr) return std::nullopt;
    const Container::SVG* canvas =
        std::get_if<Container::SVG>(&container->specific);
    if (canvas == nullptr) return std::nullopt;
    return *canvas;
}

std::optional<Container::SVG> svg_of(const Node& payload) {
    const SVGNode* element = element_of(payload);
    if (element == nullptr) return std::nullopt;
    return canvas_of_element(*element);
}

std::optional<Container::SVG> canvas_of(const Document& document) {
    if (!document.has_document()) return std::nullopt;
    const std::optional<Node> payload = document.node(document.root());
    if (!payload) return std::nullopt;
    return svg_of(*payload);
}

Outcome invalid_xml(const XmlReadError& error) {
    const SvgProblem problem =
        error.kind == XmlReadError::Kind::NoRoot ? SvgProblem::NoRootElement : SvgProblem::MalformedXml;
    return refused(Kind::Context,
                   fault::InvalidSvg{SvgDiagnostic{problem, error.line, {}, {}, {}, error.detail}});
}

StagedTree staged_tree(const ParsedSvg& parsed) {
    StagedTree staged;
    staged.root = parsed.root;
    staged.nodes.reserve(parsed.nodes.size());
    for (const ParsedNode& node : parsed.nodes) {
        staged.nodes.push_back(StagedNode{node.payload, node.children});
    }
    return staged;
}

std::string utf8_path(const std::filesystem::path& path) {
    const std::u8string bytes = path.u8string();
    return std::string{reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

std::size_t directory_rank(DirectoryEntryKind kind) {
    static constexpr std::array<std::size_t, 3> ranks{0, 1, 2};
    const auto index = static_cast<std::size_t>(kind);
    return index < ranks.size() ? ranks[index] : ranks.back();
}

std::expected<std::filesystem::path, std::string> current_directory() {
    std::error_code error;
    std::filesystem::path current = std::filesystem::current_path(error);
    if (error) return std::unexpected(std::string{"."});
    current = std::filesystem::absolute(current, error);
    if (error) return std::unexpected(std::string{"."});
    return current;
}

DirectoryEntryView directory_entry_view(
    const std::filesystem::directory_entry& entry) {
    std::error_code status_error;
    const std::filesystem::file_status status = entry.status(status_error);
    const DirectoryEntryKind kind =
        status_error ? DirectoryEntryKind::Other
                     : classify_directory_status(status);
    return DirectoryEntryView{utf8_path(entry.path().filename()), kind};
}

std::expected<std::filesystem::directory_iterator, std::string> open_directory(
    const std::string& path, const std::filesystem::path& current) {
    std::error_code error;
    std::filesystem::directory_iterator iterator{current, error};
    if (error) return std::unexpected(path);
    return iterator;
}

std::expected<std::vector<DirectoryEntryView>, std::string> collect_entries(
    const std::string& path, std::filesystem::directory_iterator iterator) {
    std::error_code error;
    std::vector<DirectoryEntryView> entries;
    const std::filesystem::directory_iterator end;
    while (iterator != end) {
        entries.push_back(directory_entry_view(*iterator));
        iterator.increment(error);
        if (error) return std::unexpected(path);
    }
    return entries;
}

std::expected<std::vector<DirectoryEntryView>, std::string> directory_entries(
    const std::string& path, const std::filesystem::path& current) {
    const std::expected<std::filesystem::directory_iterator, std::string>
        iterator = open_directory(path, current);
    if (!iterator) return std::unexpected(iterator.error());
    return collect_entries(path, *iterator);
}

std::expected<DirectoryView, std::string> read_native_directory(void*) {
    const std::expected<std::filesystem::path, std::string> current =
        current_directory();
    if (!current) return std::unexpected(current.error());

    const std::string path = utf8_path(*current);
    std::expected<std::vector<DirectoryEntryView>, std::string> entries =
        directory_entries(path, *current);
    if (!entries) return std::unexpected(std::move(entries.error()));
    return DirectoryView{path, std::move(*entries)};
}

}  // namespace

FileSystem::FileSystem(Document& document)
    : document_(document), directory_{nullptr, &read_native_directory} {}

FileSystem::FileSystem(Document& document, DirectoryReader directory)
    : document_(document), directory_(std::move(directory)) {}

Outcome FileSystem::handle(const Init& intent) {
    const std::optional<LengthPercentage> width = present_length_percentage(intent.width);
    const std::optional<LengthPercentage> height = present_length_percentage(intent.height);
    if (width && !is_finite(*width)) {
        return refused(Kind::Context, fault::NonFiniteValue{"width"});
    }
    if (height && !is_finite(*height)) {
        return refused(Kind::Context, fault::NonFiniteValue{"height"});
    }
    if (width && numeric_value(*width) <= 0.0F) {
        return refused(Kind::Context, fault::NonPositiveCanvas{"width"});
    }
    if (height && numeric_value(*height) <= 0.0F) {
        return refused(Kind::Context, fault::NonPositiveCanvas{"height"});
    }

    document_.reset(intent.width, intent.height);
    source_path_.clear();
    const std::optional<Container::SVG> canvas = canvas_of(document_);
    if (!canvas) return refused(Kind::Context, fault::InternalError{});
    return happened(Kind::Context, event::Initialized{canvas->width, canvas->height});
}

Outcome FileSystem::handle(const Read& intent) {
    const FileResult file = file_system_detail::read(intent.path);
    if (std::holds_alternative<FileReadError>(file)) {
        const FileReadError& error = std::get<FileReadError>(file);
        return refused(Kind::Context, fault::CannotReadFile{error.path});
    }

    const FileBytes& bytes = std::get<FileBytes>(file);
    const XmlReadResult xml = read_xml(bytes.bytes);
    if (std::holds_alternative<XmlReadError>(xml)) return invalid_xml(std::get<XmlReadError>(xml));

    const SvgReadResult parsed = read_svg(std::get<XmlSnapshot>(xml));
    if (std::holds_alternative<SvgDiagnostic>(parsed)) {
        return refused(Kind::Context, fault::InvalidSvg{std::get<SvgDiagnostic>(parsed)});
    }

    const ParsedSvg& document = std::get<ParsedSvg>(parsed);
    StagedTree staged = staged_tree(document);
    event::Opened opened{intent.path, document.assigned_ids, 0};
    std::string source_path = intent.path;
    document_.replace(std::move(staged));
    source_path_.swap(source_path);
    opened.elements = document_.element_count();
    return happened(Kind::Context,
                    std::move(opened));
}

Outcome FileSystem::handle(const Save& intent) {
    if (!document_.has_document()) return no_document(Kind::Context);

    const std::string target = intent.path ? *intent.path : source_path_;
    if (target.empty()) return refused(Kind::Context, fault::MissingSourcePath{});

    const std::string svg = write_svg(document_);
    const FileResult file = file_system_detail::write(target, svg);
    if (std::holds_alternative<FileWriteError>(file)) {
        const FileWriteError& error = std::get<FileWriteError>(file);
        return refused(Kind::Context, fault::CannotWriteFile{error.path});
    }

    // What was written is what the file says from here on, so the way back to the
    // state before it goes with the history that remembered it.
    document_.clear_history(true);
    return happened(Kind::Context, event::Saved{target, document_.element_count()});
}

Outcome FileSystem::handle(const ListDirectory&) {
    std::expected<DirectoryView, std::string> listing = directory_.read_current();
    if (!listing) {
        return refused(Kind::View, fault::CannotReadDirectory{std::move(listing.error())});
    }

    std::stable_sort(
        listing->entries.begin(), listing->entries.end(),
        [](const DirectoryEntryView& left, const DirectoryEntryView& right) {
            const std::size_t left_rank = directory_rank(left.kind);
            const std::size_t right_rank = directory_rank(right.kind);
            if (left_rank != right_rank) return left_rank < right_rank;
            return left.name < right.name;
        });
    return viewed(Kind::View, View{std::move(*listing)});
}

Outcome FileSystem::translate_call(const FileCall& call) {
    try {
        return call.apply(*this, call.intent);
    } catch (const std::exception& error) {
        if (const char* debug = std::getenv("SVG_EDITOR_DEBUG"); debug != nullptr && *debug != '\0') {
            std::cerr << "internal file failure: " << error.what() << '\n';
        }
        return refused(Kind::Context, fault::InternalError{});
    }
}
