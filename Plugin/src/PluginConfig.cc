#include "PluginConfig.hh"

#include <array>
#include <cctype>
#include <exception>
#include <fstream>
#include <iterator>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace svg_editor::plugin::detail {

namespace {

enum class TokenKind {
    End,
    ObjectBegin,
    ObjectEnd,
    ArrayBegin,
    ArrayEnd,
    Colon,
    Comma,
    String,
    True,
    False,
    Null,
    Number,
    Invalid,
};

struct Token {
    TokenKind kind = TokenKind::Invalid;
    std::string text;
};

struct ParseError {
    std::string message;
};

const std::unordered_map<char, TokenKind>& punctuation_tokens() {
    static const std::unordered_map<char, TokenKind> values{
        {'{', TokenKind::ObjectBegin}, {']', TokenKind::ArrayEnd},
        {'}', TokenKind::ObjectEnd},   {'[', TokenKind::ArrayBegin},
        {':', TokenKind::Colon},       {',', TokenKind::Comma},
    };
    return values;
}

const std::unordered_map<char, char>& escape_characters() {
    static const std::unordered_map<char, char> values{
        {'"', '"'}, {'\\', '\\'}, {'/', '/'}, {'b', '\b'},
        {'f', '\f'}, {'n', '\n'}, {'r', '\r'}, {'t', '\t'},
    };
    return values;
}

const std::unordered_map<std::string_view, TokenKind>& literals() {
    static const std::unordered_map<std::string_view, TokenKind> values{
        {"true", TokenKind::True},
        {"false", TokenKind::False},
        {"null", TokenKind::Null},
    };
    return values;
}

class Lexer {
public:
    explicit Lexer(std::string_view text) : text_(text) {}

    Token next() {
        skip_space();
        if (position_ == text_.size()) return {TokenKind::End, {}};
        const char first = text_[position_];
        if (const std::optional<Token> token = punctuation_token(first)) {
            return *token;
        }
        if (first == '"') return string_token();
        if (number_start(first)) return number_token();
        return identifier_token();
    }

private:
    void skip_space() {
        position_ = text_.find_first_not_of(" \t\r\n", position_);
        if (position_ == std::string_view::npos) position_ = text_.size();
    }

    std::optional<Token> punctuation_token(char character) {
        const auto found = punctuation_tokens().find(character);
        if (found == punctuation_tokens().end()) return std::nullopt;
        ++position_;
        return Token{found->second, {}};
    }

    Token string_token() {
        ++position_;
        std::string text;
        while (position_ < text_.size()) {
            const char character = text_[position_++];
            if (character == '"') return {TokenKind::String, std::move(text)};
            if (character == '\\') {
                if (!append_escape(text)) {
                    return {TokenKind::Invalid, "invalid string escape"};
                }
            } else {
                text.push_back(character);
            }
        }
        return {TokenKind::Invalid, "unterminated string"};
    }

    bool append_escape(std::string& text) {
        if (position_ == text_.size()) return false;
        const auto found = escape_characters().find(text_[position_++]);
        if (found == escape_characters().end()) return false;
        text.push_back(found->second);
        return true;
    }

    static bool number_start(char character) {
        return character == '-' ||
               std::isdigit(static_cast<unsigned char>(character)) != 0;
    }

    static bool number_character(char character) {
        return std::string_view{"0123456789+-.eE"}.find(character) !=
               std::string_view::npos;
    }

    Token number_token() {
        const std::size_t start = position_;
        while (position_ < text_.size() &&
               number_character(text_[position_])) {
            ++position_;
        }
        return {TokenKind::Number,
                std::string{text_.substr(start, position_ - start)}};
    }

    Token identifier_token() {
        const std::size_t start = position_;
        while (position_ < text_.size()) {
            const char character = text_[position_];
            if (std::isalnum(static_cast<unsigned char>(character)) == 0 &&
                character != '_') {
                break;
            }
            ++position_;
        }
        const std::string text{text_.substr(start, position_ - start)};
        const auto found = literals().find(std::string_view{text});
        if (found == literals().end()) {
            return {TokenKind::Invalid, text};
        }
        return {found->second, text};
    }

    std::string_view text_;
    std::size_t position_ = 0;
};

class Parser {
public:
    explicit Parser(std::string_view text) : lexer_(text), current_(lexer_.next()) {}

    std::vector<PluginConfigEntry> parse() {
        require(TokenKind::ObjectBegin, "expected an object");
        std::vector<PluginConfigEntry> entries;
        while (current_.kind != TokenKind::ObjectEnd) {
            parse_root_field(entries);
            consume_separator(TokenKind::ObjectEnd);
        }
        require(TokenKind::ObjectEnd, "expected the end of the object");
        if (!saw_plugins_) throw ParseError{"missing plugins array"};
        require(TokenKind::End, "unexpected content after the object");
        return entries;
    }

private:
    Token require(TokenKind kind, std::string_view expected) {
        if (current_.kind != kind) {
            throw ParseError{"expected " + std::string{expected}};
        }
        Token token = current_;
        advance();
        return token;
    }

    void advance() { current_ = lexer_.next(); }

    void consume_separator(TokenKind end) {
        if (current_.kind == end) return;
        require(TokenKind::Comma, "','");
    }

    void parse_root_field(std::vector<PluginConfigEntry>& entries) {
        const std::string key = require(TokenKind::String, "a field name").text;
        require(TokenKind::Colon, "':'");
        if (key == "plugins") {
            entries = parse_plugins();
            saw_plugins_ = true;
            return;
        }
        skip_value();
    }

    std::vector<PluginConfigEntry> parse_plugins() {
        require(TokenKind::ArrayBegin, "an array");
        std::vector<PluginConfigEntry> entries;
        while (current_.kind != TokenKind::ArrayEnd) {
            entries.push_back(parse_entry());
            consume_separator(TokenKind::ArrayEnd);
        }
        require(TokenKind::ArrayEnd, "the end of the array");
        return entries;
    }

    PluginConfigEntry parse_entry() {
        require(TokenKind::ObjectBegin, "a plugin object");
        PluginConfigEntry entry;
        while (current_.kind != TokenKind::ObjectEnd) {
            parse_entry_field(entry);
            consume_separator(TokenKind::ObjectEnd);
        }
        require(TokenKind::ObjectEnd, "the end of the plugin object");
        if (entry.module.empty()) throw ParseError{"a plugin has no module"};
        return entry;
    }

    void parse_entry_field(PluginConfigEntry& entry) {
        const std::string key = require(TokenKind::String, "a field name").text;
        require(TokenKind::Colon, "':'");
        if (key == "module") {
            entry.module = require(TokenKind::String, "a module path").text;
            return;
        }
        if (key == "enabled") {
            entry.enabled = parse_boolean();
            return;
        }
        skip_value();
    }

    bool parse_boolean() {
        if (current_.kind == TokenKind::True) {
            advance();
            return true;
        }
        if (current_.kind == TokenKind::False) {
            advance();
            return false;
        }
        throw ParseError{"expected true or false"};
    }

    void skip_value() {
        if (current_.kind == TokenKind::ObjectBegin) {
            skip_object();
            return;
        }
        if (current_.kind == TokenKind::ArrayBegin) {
            skip_array();
            return;
        }
        advance_value();
    }

    void skip_object() {
        require(TokenKind::ObjectBegin, "an object");
        while (current_.kind != TokenKind::ObjectEnd) {
            static_cast<void>(require(TokenKind::String, "a field name"));
            require(TokenKind::Colon, "':'");
            skip_value();
            consume_separator(TokenKind::ObjectEnd);
        }
        require(TokenKind::ObjectEnd, "the end of the object");
    }

    void skip_array() {
        require(TokenKind::ArrayBegin, "an array");
        while (current_.kind != TokenKind::ArrayEnd) {
            skip_value();
            consume_separator(TokenKind::ArrayEnd);
        }
        require(TokenKind::ArrayEnd, "the end of the array");
    }

    void advance_value() {
        if (current_.kind == TokenKind::String ||
            current_.kind == TokenKind::Number ||
            current_.kind == TokenKind::True ||
            current_.kind == TokenKind::False ||
            current_.kind == TokenKind::Null) {
            advance();
            return;
        }
        throw ParseError{"expected a JSON value"};
    }

    Lexer lexer_;
    Token current_;
    bool saw_plugins_ = false;
};

}  // namespace

std::expected<std::vector<PluginConfigEntry>, std::string> read_plugin_config(
    const std::filesystem::path& path) {
    std::ifstream file{path, std::ios::binary};
    if (!file) return std::unexpected("cannot read plugin config: " + path.string());
    const std::string text{std::istreambuf_iterator<char>{file},
                           std::istreambuf_iterator<char>{}};
    try {
        return Parser{text}.parse();
    } catch (const ParseError& error) {
        return std::unexpected(error.message);
    }
}

}  // namespace svg_editor::plugin::detail
