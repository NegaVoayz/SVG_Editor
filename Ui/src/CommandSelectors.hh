#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

#include "Quoting.hh"
#include "Syntax.hh"

struct CommandSelectors {
    svg_editor::ir::EditTarget target = svg_editor::ir::EditTarget::Default;
    svg_editor::ir::EditScope scope = svg_editor::ir::EditScope::Default;
};

namespace command_selectors_detail {

enum class SelectorKind {
    Target,
    Scope,
};

struct SelectorChoice {
    SelectorKind kind;
    svg_editor::ir::EditTarget target = svg_editor::ir::EditTarget::Default;
    svg_editor::ir::EditScope scope = svg_editor::ir::EditScope::Default;
};

struct StringHash {
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

inline const std::unordered_map<std::string_view, SelectorChoice, StringHash,
                                std::equal_to<>>&
selector_choices() {
    static const std::unordered_map<std::string_view, SelectorChoice, StringHash,
                                    std::equal_to<>>
        values{
            {"transform",
             {SelectorKind::Target, svg_editor::ir::EditTarget::Transform}},
            {"params", {SelectorKind::Target, svg_editor::ir::EditTarget::Params}},
            {"direct", {SelectorKind::Target, svg_editor::ir::EditTarget::Params}},
            {"cascade",
             {SelectorKind::Scope, svg_editor::ir::EditTarget::Default,
              svg_editor::ir::EditScope::Cascade}},
            {"restrict",
             {SelectorKind::Scope, svg_editor::ir::EditTarget::Default,
              svg_editor::ir::EditScope::Restrict}},
        };
    return values;
}

}  // namespace command_selectors_detail

inline void apply_target(CommandSelectors& selectors,
                         const command_selectors_detail::SelectorChoice& choice,
                         std::string_view owner) {
    if (selectors.target != svg_editor::ir::EditTarget::Default) {
        throw ParseFailed{std::string{owner} +
                          " takes one target selector: transform or params"};
    }
    selectors.target = choice.target;
}

inline void apply_scope(CommandSelectors& selectors,
                        const command_selectors_detail::SelectorChoice& choice,
                        std::string_view owner) {
    if (selectors.scope != svg_editor::ir::EditScope::Default) {
        throw ParseFailed{std::string{owner} +
                          " takes one scope selector: cascade or restrict"};
    }
    selectors.scope = choice.scope;
}

inline void apply_choice(CommandSelectors& selectors,
                         const command_selectors_detail::SelectorChoice& choice,
                         std::string_view owner) {
    if (choice.kind == command_selectors_detail::SelectorKind::Target) {
        apply_target(selectors, choice, owner);
    } else {
        apply_scope(selectors, choice, owner);
    }
}

inline const command_selectors_detail::SelectorChoice& choice_of(
    const std::string& word, std::string_view owner) {
    const auto choice = command_selectors_detail::selector_choices().find(word);
    if (choice == command_selectors_detail::selector_choices().end()) {
        throw ParseFailed{"unknown " + std::string{owner} + " selector " +
                          quote_if_needed(word) +
                          ": expected transform, params, cascade or restrict"};
    }
    return choice->second;
}

inline bool invalid_selector_combination(const CommandSelectors& selectors) {
    return selectors.target == svg_editor::ir::EditTarget::Transform &&
           selectors.scope != svg_editor::ir::EditScope::Default;
}

// The two selectors are independent words, so either order reads the same. A target or a
// scope said twice is refused instead of letting the last one win silently.
inline CommandSelectors edit_selectors(const Words& words, std::size_t first, std::string_view command) {
    CommandSelectors selectors;
    const std::string owner{command};
    for (std::size_t index = first; index < words.size(); ++index) {
        apply_choice(selectors, choice_of(words[index], owner), owner);
    }
    if (invalid_selector_combination(selectors)) {
        throw ParseFailed{"transform does not take cascade or restrict"};
    }
    return selectors;
}
