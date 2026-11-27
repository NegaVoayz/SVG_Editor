#pragma once

#include "Command.hh"

// The registration functions of the one-command-per-source core plugins. They are grouped
// here only so the explicit composition list in Command.cc has one declaration surface.
void register_tree_command(CoreCommandRegistry& commands);
void register_show_command(CoreCommandRegistry& commands);
void register_history_command(CoreCommandRegistry& commands);
void register_zoom_command(CoreCommandRegistry& commands);
void register_canvas_command(CoreCommandRegistry& commands);
void register_help_command(CoreCommandRegistry& commands);
void register_create_command(CoreCommandRegistry& commands);
void register_delete_command(CoreCommandRegistry& commands);
void register_move_command(CoreCommandRegistry& commands);
void register_scale_command(CoreCommandRegistry& commands);
void register_set_command(CoreCommandRegistry& commands);
void register_group_command(CoreCommandRegistry& commands);
void register_ungroup_command(CoreCommandRegistry& commands);
void register_addto_command(CoreCommandRegistry& commands);
void register_front_command(CoreCommandRegistry& commands);
void register_back_command(CoreCommandRegistry& commands);
void register_undo_command(CoreCommandRegistry& commands);
void register_redo_command(CoreCommandRegistry& commands);
void register_checkout_command(CoreCommandRegistry& commands);
void register_init_command(CoreCommandRegistry& commands);
void register_read_command(CoreCommandRegistry& commands);
void register_save_command(CoreCommandRegistry& commands);
void register_dir_command(CoreCommandRegistry& commands);
