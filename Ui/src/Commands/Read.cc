#include "Command.hh"

namespace {

Request parse_read(const Words& words) {
    expect(words.size(), 2, "read takes '<file.svg>'");
    return svg_editor::operation::Operation{
        svg_editor::operation::Read{words[1]}};
}

}  // namespace

void register_read_command(CoreCommandRegistry& commands) {
    commands.add_command("read", parse_read);
    commands.add_help(CommandSection::Context, 20,
                      "           read <file.svg>        a document, naming what it left unnamed\n");
}
