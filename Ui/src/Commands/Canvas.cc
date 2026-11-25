#include "Command.hh"

namespace {

// One word answers two ways: with nothing after it this is `show /`, and with a size it is
// a change. The command therefore has one binding and two help rows in different sections.
Request parse_canvas(const Words& words) {
    if (words.size() == 1) {
        return svg_editor::operation::Operation{
            svg_editor::operation::Show{svg_editor::operation::EntityRef::root()}};
    }
    expect_between(words.size(), 2, 3, "canvas takes a new width, with an optional height");
    svg_editor::operation::SetCanvas intent;
    intent.width = maybe_length_percentage(length_of(words[1]));
    if (words.size() == 3) intent.height = maybe_length_percentage(length_of(words[2]));
    return svg_editor::operation::Operation{intent};
}

}  // namespace

void register_canvas_command(CoreCommandRegistry& commands) {
    commands.add_command("canvas", parse_canvas);
    commands.add_help(CommandSection::View, 50,
                      "           canvas                 the document's size, which is the root's\n");
    commands.add_help(CommandSection::Change, 70,
                      "           canvas <w> [h]         a new size, and the history starts over\n");
}
