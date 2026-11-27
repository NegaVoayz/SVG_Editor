// The built-in text grammar. Element creation is intentionally absent: `create <kind>` is
// supplied by the Basic operation DLL, and its parser is exercised through Interpreter.
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

#include "Command.hh"
#include "IntentParser.hh"

namespace {

namespace op = svg_editor::ir;

using Intent = op::Operation;
using Set = op::SetProperty;
using Delete = op::Delete;
using Move = op::Move;
using ScaleBy = op::ScaleBy;
using Group = op::Group;
using DisplayZoom = std::variant_alternative_t<1, Request>;

int failures = 0;
const CoreCommandRegistry command_registry = make_core_command_registry();

Request parse(std::string_view line) { return ::parse(line, command_registry); }
Request parse_tokens(std::span<const std::string> words) {
    return ::parse_tokens(words, command_registry);
}

void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

template<typename T>
bool holds(const Request& line) {
    return std::holds_alternative<Intent>(line) &&
           std::holds_alternative<T>(std::get<Intent>(line));
}

template<>
bool holds<DisplayZoom>(const Request& line) {
    return std::holds_alternative<DisplayZoom>(line);
}

template<typename T>
const T& as(const Request& line) {
    return std::get<T>(std::get<Intent>(line));
}

template<>
const DisplayZoom& as<DisplayZoom>(const Request& line) {
    return std::get<DisplayZoom>(line);
}

bool refuses(const Request& line) { return std::holds_alternative<ParseError>(line); }
const std::string& complaint(const Request& line) {
    return std::get<ParseError>(line).message;
}

}  // namespace

#define CHECK(condition) check((condition), #condition, __LINE__)

void check_properties_and_motion() {
    const Request set_x = parse("set box x 50");
    CHECK(holds<Set>(set_x));
    if (holds<Set>(set_x)) {
        CHECK(as<Set>(set_x).node.id == "box");
        CHECK(as<Set>(set_x).name == "x");
        CHECK(as<Set>(set_x).value == "50");
    }
    CHECK(refuses(parse("set box x")));

    const Request moved = parse("move layer 5px 50%");
    CHECK(holds<Move>(moved));
    if (holds<Move>(moved)) {
        CHECK(as<Move>(moved).node.id == "layer");
        CHECK(std::get<Length>(as<Move>(moved).dx).unit == Length::Unit::Px);
        CHECK(std::get<Percentage>(as<Move>(moved).dy).value == 50.0F);
    }
    CHECK(holds<Move>(parse("move layer 5 6 transform")));
    CHECK(holds<Move>(parse("move layer 5 6 params cascade")));
    CHECK(refuses(parse("move layer 1 1 transform cascade")));
    CHECK(refuses(parse("move layer 1 1 sideways")));
}

void check_scale_request() {
    const Request scaled = parse("scale layer 2.5");
    CHECK(holds<ScaleBy>(scaled));
    if (holds<ScaleBy>(scaled)) CHECK(as<ScaleBy>(scaled).factor == 2.5F);
    CHECK(refuses(parse("scale layer wide")));
}

void check_group_request() {
    const Request grouped = parse("group pair box ruler");
    CHECK(holds<Group>(grouped));
    if (holds<Group>(grouped)) {
        CHECK(as<Group>(grouped).id == "pair");
        CHECK(as<Group>(grouped).nodes.size() == 2);
    }
    CHECK(refuses(parse("group pair")));
}

void check_delete_request() {
    const Request deleted = parse("delete #3");
    CHECK(holds<Delete>(deleted));
    if (holds<Delete>(deleted)) CHECK(as<Delete>(deleted).node.id == "#3");
    CHECK(holds<Delete>(parse("delete /")));
}

void check_frontend_requests() {
    CHECK(command_registry.find("show")->read_flow != nullptr);
    CHECK(refuses(parse("show box")));

    const Request zoom = parse("zoom 2");
    CHECK(holds<DisplayZoom>(zoom));
    if (holds<DisplayZoom>(zoom)) CHECK(as<DisplayZoom>(zoom).factor == 2.0F);
    CHECK(refuses(parse("zoom 0")));

    CHECK(std::holds_alternative<Comment>(parse("# a note; with punctuation")));

    // `create` now belongs to a DLL. The fallback grammar has no shape family of its own.
    const Request no_create = parse("create rect r 0 0 1 1");
    CHECK(refuses(no_create));
    if (refuses(no_create)) {
        CHECK(complaint(no_create) ==
              "error: unknown shape type: rect (is the plugin loaded?)");
    }

    CHECK(std::holds_alternative<Help>(parse("help")));
    CHECK(std::holds_alternative<Exit>(parse("exit")));
    CHECK(holds<op::ListDirectory>(parse("dir")));
    CHECK(refuses(parse("dir extra")));
    CHECK(refuses(parse("frobnicate")));
}

void check_token_grammar() {
    const std::vector<std::string> set_tokens =
        tokenize("set r fill rgb(0, 255, 0)");
    CHECK(set_tokens.size() == 4);
    if (set_tokens.size() == 4) CHECK(set_tokens[3] == "rgb(0, 255, 0)");
    CHECK(holds<Set>(parse_tokens(set_tokens)));

    const Request transformed =
        parse("set layer transform \"rotate(30 10 20) skewX(15)\"");
    CHECK(holds<Set>(transformed));
    if (holds<Set>(transformed)) {
        CHECK(as<Set>(transformed).value == "rotate(30 10 20) skewX(15)");
    }
}

int main() {
    check_properties_and_motion();
    check_scale_request();
    check_group_request();
    check_delete_request();
    check_frontend_requests();
    check_token_grammar();
    return failures == 0 ? 0 : 1;
}
