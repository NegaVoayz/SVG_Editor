#pragma once

#include <span>
#include <string>
#include <vector>
#include <string_view>
#include <variant>

#include "Operation.hh"

class CoreCommandRegistry;

// The text front end's half of the pipeline: one line in, one structured
// instruction out. Every piece of syntax lives on this side of the boundary - what
// a length looks like, what a fill looks like, which words make an instruction - so
// nothing above the ui layer ever sees the text a user typed.
struct ParseError {
    std::string message;
};

// The one instruction that never leaves this layer: what the commands are is the
// front end's own business, so the front end answers this one itself.
struct Help {};

// Stop the front end without changing the document. Like help, this belongs here because
// the lifetime of the textual session is the front end's, not the pipeline's.
struct Exit {};

// A line whose first non-space character is '#'. It is not an instruction: it documents
// the session and asks the pipeline for nothing.
struct Comment {};

// Display scale belongs to the text front end. It is neither document data nor an IR
// operation, so it never enters a transaction.
struct Zoom {
    float factor = 1.0F;
};

// What one line asked for: an instruction for the pipeline, the front end's own help,
// an exit, a comment, or the reason the line could not be read.
using Request =
    std::variant<svg_editor::ir::Operation, Zoom, Help, Exit, Comment, ParseError>;

// The instructions this front end understands, for a usage line and for the
// complaint an unknown word gets.
std::string usage(const CoreCommandRegistry& commands);

// Whether the first non-space character is '#', which makes the rest of the line a
// comment rather than an instruction or a semicolon-separated list of them.
bool starts_comment(std::string_view line);

// One line in, an intent or the reason it could not be read. A quoted run is one word,
// so a text element's content may hold spaces, and \" and \\ are the escapes that let
// it hold a quote or a backslash.
Request parse(std::string_view line, const CoreCommandRegistry& commands);

// The same tokenization the parser uses, exposed so the CLI can decide whether the first
// word belongs to a loaded plugin before handing the line to the built-in grammar.
std::vector<std::string> tokenize(std::string_view line);

// Parse tokens that have already been split. Plugin commands receive this same vector as
// a non-owning ParsedCommandView.
Request parse_tokens(std::span<const std::string> words, const CoreCommandRegistry& commands);
