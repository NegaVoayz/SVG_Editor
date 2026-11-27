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

// One line, split into the words an instruction is made of. Two things can put a
// space inside a word: a quoted run, and an open bracket - "rgb(0, 255, 0)" is one
// word. A bracket left open runs to the end of the line, which the value parser then
// refuses with a sentence of its own.
Words words_of(std::string_view line) {
    Words words;
    std::size_t index = 0;
    while (index < line.size()) {
        if (std::isspace(static_cast<unsigned char>(line[index])) != 0) {
            ++index;
            continue;
        }

        std::string word;
        if (line[index] == '"') {
            for (++index; index < line.size(); ++index) {
                const char character = line[index];
                if (character == '\\' && index + 1 < line.size()) {
                    const char escaped = line[index + 1];
                    if (escaped == '"' || escaped == '\\') {
                        word.push_back(escaped);
                        ++index;
                        continue;
                    }
                }
                if (character == '"') {
                    ++index;  // the closing quote belongs to the syntax, not to the word
                    break;
                }
                word.push_back(character);
            }
        } else {
            int brackets = 0;
            for (; index < line.size(); ++index) {
                const char character = line[index];
                if (character == '(') ++brackets;
                if (character == ')') --brackets;
                if (brackets <= 0 && std::isspace(static_cast<unsigned char>(character)) != 0) break;
                word.push_back(character);
            }
        }
        words.push_back(std::move(word));
    }
    return words;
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
            if (command->read == nullptr) {
                throw ParseFailed{"error: " + quoted(words.front()) +
                                  " requires the read-command flow"};
            }
            const Words copy{words.begin(), words.end()};
            return command->read(copy);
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
