#include "Command.hh"
#include "InterpreterApi.hh"
#include "Read.hh"

namespace {

svg_editor::ir::Result read_show(
    svg_editor::interpreter::ParsedCommandView command,
    svg_editor::ir::ReadFlow& flow) {
    if (command.arguments().size() != 1) {
        return svg_editor::ir::Result{
            svg_editor::ir::ResultKind::Unknown,
            svg_editor::ir::Failure{"", "parse", "show takes '<id>'"}};
    }
    return svg_editor::ir::read_node(
        flow, reference_of(command.arguments().front()));
}

}  // namespace

void register_show_command(CoreCommandRegistry& commands) {
    commands.add_read_command("show", &read_show);
    commands.add_help(CommandSection::View, 20,
                      "           show <id>              one element's attributes and parent\n");
}
