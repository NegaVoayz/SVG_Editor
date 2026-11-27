// The boundary of the front end: one line in, one structured instruction out. The line is
// split into words here, the first of them is looked up in the core command registry, and
// that reader turns the rest of the words into an instruction. A word that is registered
// nowhere is the one refusal this file writes by itself.
//
// The parts are next to this file: the shape a reader is written in and what one word spells
// are in Syntax, the registry and its explicit composition are in Command, and the element
// kinds `create` builds in Create.
#include "IntentParser.hh"

#include <cctype>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Command.hh"
#include "Quoting.hh"

namespace {

bool is_space(char character) {
    return std::isspace(static_cast<unsigned char>(character)) != 0;
}

bool escapable(char character) {
    return character == '"' || character == '\\';
}

bool is_escape(std::string_view line, std::size_t index) {
    return line[index] == '\\' && index + 1 < line.size() &&
           escapable(line[index + 1]);
}

enum class QuoteStep { Appended, Skipped, Closed };

QuoteStep quoted_step(std::string& word, std::string_view line,
                      std::size_t& cursor) {
    if (line[cursor] == '"') {
        ++cursor;
        return QuoteStep::Closed;
    }
    if (is_escape(line, cursor)) {
        word.push_back(line[cursor + 1]);
        cursor += 2;
        return QuoteStep::Skipped;
    }
    word.push_back(line[cursor]);
    ++cursor;
    return QuoteStep::Appended;
}

std::size_t quoted_end(std::string& word, std::string_view line,
                       std::size_t cursor) {
    while (cursor < line.size()) {
        if (quoted_step(word, line, cursor) == QuoteStep::Closed) break;
    }
    return cursor;
}

std::size_t append_quoted(Words& words, std::string_view line,
                          std::size_t index) {
    std::string word;
    const std::size_t cursor = quoted_end(word, line, index + 1);
    words.push_back(std::move(word));
    return cursor;
}

void track_bracket(int& brackets, char character) {
    if (character == '(') ++brackets;
    if (character == ')') --brackets;
}

bool word_ends(int brackets, char character) {
    return brackets <= 0 && is_space(character);
}

std::size_t append_plain(Words& words, std::string_view line,
                         std::size_t index) {
    std::string word;
    int brackets = 0;
    std::size_t cursor = index;
    while (cursor < line.size()) {
        const char character = line[cursor];
        track_bracket(brackets, character);
        if (word_ends(brackets, character)) break;
        word.push_back(character);
        ++cursor;
    }
    words.push_back(std::move(word));
    return cursor;
}

std::size_t skip_space(std::string_view line, std::size_t index) {
    while (index < line.size() && is_space(line[index])) ++index;
    return index;
}

std::size_t append_word(Words& words, std::string_view line,
                        std::size_t index) {
    return line[index] == '"' ? append_quoted(words, line, index)
                              : append_plain(words, line, index);
}

// One line, split into the words an instruction is made of. Two things can put a
// space inside a word: a quoted run, and an open bracket - "rgb(0, 255, 0)" is one
// word. A bracket left open runs to the end of the line, which the value parser then
// refuses with a sentence of its own.
Words words_of(std::string_view line) {
    Words words;
    std::size_t index = skip_space(line, 0);
    while (index < line.size()) {
        index = skip_space(line, append_word(words, line, index));
    }
    return words;
}

Request read_word(std::span<const std::string> words,
                  const CoreCommand& command) {
    if (command.read == nullptr) {
        throw ParseFailed{"error: " + quoted(words.front()) +
                          " requires the read-command flow"};
    }
    const Words copy{words.begin(), words.end()};
    return command.read(copy);
}

}  // namespace

bool starts_comment(std::string_view line) {
    const std::size_t first = line.find_first_not_of(" \t\r\n");
    return first != std::string_view::npos && line[first] == '#';
}

std::string usage(const CoreCommandRegistry& commands) { return commands.usage(); }

std::vector<std::string> tokenize(std::string_view line) { return words_of(line); }

Request parse_tokens(std::span<const std::string> words, const CoreCommandRegistry& commands) {
    try {
        if (words.empty()) throw ParseFailed{"an empty instruction"};
        if (const CoreCommand* command = commands.find(words.front())) {
            return read_word(words, *command);
        }
        throw ParseFailed{"error: unknown instruction " + quoted(words.front()) + ", try \"help\""};
    } catch (const ParseFailed& failure) {
        return ParseError{failure.message};
    }
}

Request parse(std::string_view line, const CoreCommandRegistry& commands) {
    if (starts_comment(line)) return Comment{};
    return parse_tokens(tokenize(line), commands);
}
