#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "Quoting.hh"
#include "Syntax.hh"

struct CommandSelectors {
    EditTarget target = EditTarget::Default;
    EditScope scope = EditScope::Default;
};

// The two selectors are independent words, so either order reads the same. A target or a
// scope said twice is refused instead of letting the last one win silently.
inline CommandSelectors edit_selectors(const Words& words, std::size_t first, std::string_view command) {
    CommandSelectors selectors;
    const std::string owner{command};
    for (std::size_t index = first; index < words.size(); ++index) {
        const std::string& word = words[index];
        if (word == "transform") {
            if (selectors.target != EditTarget::Default) {
                throw ParseFailed{owner + " takes one target selector: transform or params"};
            }
            selectors.target = EditTarget::Transform;
        } else if (word == "params" || word == "direct") {
            if (selectors.target != EditTarget::Default) {
                throw ParseFailed{owner + " takes one target selector: transform or params"};
            }
            selectors.target = EditTarget::Params;
        } else if (word == "cascade") {
            if (selectors.scope != EditScope::Default) {
                throw ParseFailed{owner + " takes one scope selector: cascade or restrict"};
            }
            selectors.scope = EditScope::Cascade;
        } else if (word == "restrict") {
            if (selectors.scope != EditScope::Default) {
                throw ParseFailed{owner + " takes one scope selector: cascade or restrict"};
            }
            selectors.scope = EditScope::Restrict;
        } else {
            throw ParseFailed{"unknown " + owner + " selector " + quote_if_needed(word) +
                              ": expected transform, params, cascade or restrict"};
        }
    }
    if (selectors.target == EditTarget::Transform && selectors.scope != EditScope::Default) {
        throw ParseFailed{"transform does not take cascade or restrict"};
    }
    return selectors;
}
