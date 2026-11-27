// The core command registry and its explicit composition list. Readers live in their own
// command modules; this file only provides the registration mechanism and says which
// compiled modules exist. There is deliberately no static-constructor registration order.
#include "Command.hh"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "Commands.hh"

namespace {

constexpr std::array command_sections{
    CommandSection::View,
    CommandSection::Change,
    CommandSection::Context,
};

constexpr std::array plugins{
    CoreCommandPlugin{"tree", register_tree_command},
    CoreCommandPlugin{"show", register_show_command},
    CoreCommandPlugin{"history", register_history_command},
    CoreCommandPlugin{"zoom", register_zoom_command},
    CoreCommandPlugin{"canvas", register_canvas_command},
    CoreCommandPlugin{"help", register_help_command},
    CoreCommandPlugin{"create", register_create_command},
    CoreCommandPlugin{"delete", register_delete_command},
    CoreCommandPlugin{"move", register_move_command},
    CoreCommandPlugin{"scale", register_scale_command},
    CoreCommandPlugin{"set", register_set_command},
    CoreCommandPlugin{"group", register_group_command},
    CoreCommandPlugin{"ungroup", register_ungroup_command},
    CoreCommandPlugin{"addto", register_addto_command},
    CoreCommandPlugin{"front", register_front_command},
    CoreCommandPlugin{"back", register_back_command},
    CoreCommandPlugin{"undo", register_undo_command},
    CoreCommandPlugin{"redo", register_redo_command},
    CoreCommandPlugin{"checkout", register_checkout_command},
    CoreCommandPlugin{"init", register_init_command},
    CoreCommandPlugin{"read", register_read_command},
    CoreCommandPlugin{"save", register_save_command},
    CoreCommandPlugin{"dir", register_dir_command},
};

}  // namespace

void CoreCommandRegistry::add_command(std::string_view name, Reader read) {
    if (name.empty() || name.find_first_of(" \t\r\n") != std::string_view::npos) {
        throw std::invalid_argument("a core command needs one non-empty word");
    }
    if (read == nullptr) throw std::invalid_argument("core command '" + std::string{name} + "' has no reader");
    if (find(name) != nullptr) throw std::invalid_argument("duplicate core command: " + std::string{name});
    command_indices_.emplace(std::string{name}, commands_.size());
    commands_.push_back(CoreCommand{std::string{name}, read, nullptr});
}

void CoreCommandRegistry::add_read_command(
    std::string_view name,
    CoreReadHandler read_flow) {
    if (name.empty() || name.find_first_of(" \t\r\n") != std::string_view::npos) {
        throw std::invalid_argument(
            "a core command needs one non-empty word");
    }
    if (read_flow == nullptr) {
        throw std::invalid_argument("core command '" + std::string{name} +
                                    "' has no read handler");
    }
    if (find(name) != nullptr) {
        throw std::invalid_argument("duplicate core command: " +
                                    std::string{name});
    }
    command_indices_.emplace(std::string{name}, commands_.size());
    commands_.push_back(CoreCommand{std::string{name}, nullptr, read_flow});
}

void CoreCommandRegistry::add_help(CommandSection section, std::size_t order, std::string text) {
    if (text.empty()) throw std::invalid_argument("a core command help line cannot be empty");
    help_.push_back(CoreHelpLine{section, order, std::move(text)});
}

const CoreCommand* CoreCommandRegistry::find(std::string_view name) const {
    const auto found = command_indices_.find(name);
    return found == command_indices_.end() ? nullptr : &commands_[found->second];
}

std::string CoreCommandRegistry::usage() const {
    std::string text;
    for (const CommandSection section : command_sections) {
        std::vector<const CoreHelpLine*> lines;
        for (const CoreHelpLine& line : help_) {
            if (line.section == section) lines.push_back(&line);
        }
        std::stable_sort(lines.begin(), lines.end(), [](const CoreHelpLine* left, const CoreHelpLine* right) {
            return left->order < right->order;
        });
        for (const CoreHelpLine* line : lines) text += line->text;
    }
    text += "  a node is an SVG id; '/' or the reserved word 'svg' names the root\n"
            "  a line starting with '#' is a comment; quoted text accepts \\\" and \\\\\n";
    return text;
}

std::span<const CoreCommandPlugin> core_command_plugins() { return plugins; }

CoreCommandRegistry make_core_command_registry() {
    CoreCommandRegistry commands;
    for (const CoreCommandPlugin& plugin : plugins) plugin.register_commands(commands);
    return commands;
}
