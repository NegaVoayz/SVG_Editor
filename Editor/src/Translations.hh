#pragma once

#include <stdexcept>
#include <string>
#include <string_view>

#include "Editor.hh"
#include "Intent.hh"

// The one element more than one file builds. A command builds its own element, but the
// three that rearrange the tree - `group` in particular - have to make one out of nothing
// to have somewhere to put what they take, so it is declared here and defined next to the
// other builders in Create.cc.
Node make_group(std::string svg_id);

// Every user edit takes the next id from the process coordinator and hands it to
// MVCCHive explicitly. The hive's native commit id is then the shared checkout id,
// including for an empty commit a second hive needs in order to stay aligned. A user
// translation never needs that alignment case: an edit that staged nothing is a broken
// translation, not a history entry with no outcome.
inline void commit_edit(Transaction& edit) {
    if (edit.empty()) throw std::logic_error("Editor: an instruction staged no edit");
    edit.commit(next_commit_id());
}
