#include "SvgDocument.hh"

#include <array>
#include <cstddef>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

constexpr std::array<std::string_view, 128> text_escapes() {
    std::array<std::string_view, 128> escapes{};
    escapes[static_cast<unsigned char>('&')] = "&amp;";
    escapes[static_cast<unsigned char>('<')] = "&lt;";
    escapes[static_cast<unsigned char>('>')] = "&gt;";
    escapes[static_cast<unsigned char>('\r')] = "&#13;";
    return escapes;
}

constexpr std::array<std::string_view, 128> attribute_escapes() {
    auto escapes = text_escapes();
    escapes[static_cast<unsigned char>('"')] = "&quot;";
    escapes[static_cast<unsigned char>('\n')] = "&#10;";
    escapes[static_cast<unsigned char>('\t')] = "&#9;";
    return escapes;
}

template<std::size_t Size>
void append_escaped(std::string& escaped, std::string_view text,
                    const std::array<std::string_view, Size>& table) {
    for (const char character : text) {
        const auto byte = static_cast<unsigned char>(character);
        const std::string_view replacement =
            byte < table.size() ? table[byte] : std::string_view{};
        if (replacement.empty()) {
            escaped.push_back(character);
        } else {
            escaped += replacement;
        }
    }
}

std::string escaped_text(std::string_view text) {
    static constexpr auto escapes = text_escapes();
    std::string escaped;
    escaped.reserve(text.size());
    append_escaped(escaped, text, escapes);
    return escaped;
}

std::string escaped_attribute(std::string_view text) {
    static constexpr auto escapes = attribute_escapes();
    std::string escaped;
    escaped.reserve(text.size());
    append_escaped(escaped, text, escapes);
    return escaped;
}

void indent(std::string& out, std::size_t depth) {
    out.append(depth * 2, ' ');
}

bool has_text_child(const SvgNode& node) {
    for (const SvgNode& child : node.children()) {
        if (child.is_text()) return true;
    }
    return false;
}

void append_attributes(const SvgNode& node, std::string& out) {
    for (const SvgAttribute& attribute : node.attributes()) {
        out += ' ';
        out += attribute.name;
        out += "=\"";
        out += escaped_attribute(attribute.value);
        out += '"';
    }
}

void append_open_tag(const SvgNode& node, std::string& out) {
    out += '<';
    out += node.name();
    append_attributes(node, out);
}

void append_empty_element(const SvgNode& node, bool inline_node,
                          std::string& out) {
    append_open_tag(node, out);
    out += "/>";
    if (!inline_node) out += '\n';
}

void append_inline_text(const SvgNode& child, std::string& out) {
    out += escaped_text(child.content());
}

void append_child(const SvgNode& child, std::size_t depth,
                  bool inline_children, std::string& out);

void append_children(const SvgNode& node, std::size_t depth,
                     bool inline_children, std::string& out) {
    for (const SvgNode& child : node.children()) {
        append_child(child, depth + 1, inline_children, out);
    }
}

void append_close_tag(const SvgNode& node, bool inline_node,
                      std::string& out) {
    out += "</";
    out += node.name();
    out += '>';
    if (!inline_node) out += '\n';
}

void append_closing(const SvgNode& node, std::size_t depth, bool inline_node,
                    bool inline_children, std::string& out) {
    if (!inline_children) indent(out, depth);
    append_close_tag(node, inline_node, out);
}

void append_element_body(const SvgNode& node, std::size_t depth,
                         bool inline_node, std::string& out) {
    append_open_tag(node, out);
    out += '>';
    const bool inline_children = has_text_child(node);
    if (!inline_children) out += '\n';
    append_children(node, depth, inline_children, out);
    append_closing(node, depth, inline_node, inline_children, out);
}

void append_element(const SvgNode& node, std::size_t depth, bool inline_node,
                    std::string& out) {
    if (!inline_node) indent(out, depth);
    if (node.children().empty()) {
        append_empty_element(node, inline_node, out);
        return;
    }
    append_element_body(node, depth, inline_node, out);
}

void append_child(const SvgNode& child, std::size_t depth,
                  bool inline_children, std::string& out) {
    if (child.is_text()) {
        append_inline_text(child, out);
        return;
    }
    append_element(child, depth, inline_children, out);
}

}  // namespace

namespace file_system_detail {

FileResult read(std::string_view path) {
    std::ifstream file{std::string(path), std::ios::binary};
    if (!file) return FileReadError{std::string(path)};
    std::ostringstream bytes;
    bytes << file.rdbuf();
    if (file.bad()) return FileReadError{std::string(path)};
    return FileBytes{bytes.str()};
}

FileResult write(std::string_view path, std::string_view text) {
    std::ofstream file{std::string(path), std::ios::binary | std::ios::trunc};
    if (!file) return FileWriteError{std::string(path)};
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!file) return FileWriteError{std::string(path)};
    return FileWritten{};
}

std::string svg_document(const SvgNode& root) {
    if (root.is_text()) {
        throw std::logic_error("svg_document: the root is character data");
    }
    std::string out = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    append_element(root, 0, false, out);
    out.pop_back();
    return out;
}

}  // namespace file_system_detail
