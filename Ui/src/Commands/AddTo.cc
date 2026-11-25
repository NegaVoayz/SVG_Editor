#include "Command.hh"

namespace {

Request parse_addto(const Words& words) {
    expect(words.size(), 3, "addto takes '<gid> <id>'");
    return svg_editor::operation::Operation{svg_editor::operation::AddTo{
        reference_of(words[1]), reference_of(words[2])}};
}

}  // namespace

void register_addto_command(CoreCommandRegistry& commands) {
    commands.add_command("addto", parse_addto);
}
