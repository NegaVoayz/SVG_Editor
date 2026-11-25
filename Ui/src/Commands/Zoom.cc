#include "Command.hh"

namespace {

Request parse_zoom(const Words& words) {
    expect(words.size(), 2, "zoom takes '<factor>'");
    const float factor = factor_of(words[1]);
    if (factor <= 0.0F) throw ParseFailed{"zoom factor must be greater than zero"};
    return svg_editor::operation::Operation{
        svg_editor::operation::Zoom{factor}};
}

}  // namespace

void register_zoom_command(CoreCommandRegistry& commands) {
    commands.add_command("zoom", parse_zoom);
    commands.add_help(CommandSection::View, 40,
                      "           zoom <factor>          set the display scale without changing the document\n");
}
