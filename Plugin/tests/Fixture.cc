#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Intent.hh"
#include "Outcome.hh"
#include "Plugin.hh"

namespace {

using namespace svg_editor::plugin;

#if !FIXTURE_SECOND
LengthPercentage units(float value) {
    return Length{value, Length::Unit::UserUnit};
}
#endif

Outcome first(ParsedCommandView, PluginSession&) {
#if FIXTURE_SECOND
    return viewed(Kind::View, View{PluginText{"second"}});
#else
    return viewed(Kind::View, View{PluginText{"first"}});
#endif
}

Outcome echo(ParsedCommandView command, PluginSession&) {
    std::string text;
    for (const std::string& word : command.words) {
        if (!text.empty()) text += '|';
        text += word;
    }
    return viewed(Kind::View, View{PluginText{std::move(text)}});
}

#if !FIXTURE_SECOND
std::vector<TreeChangeIntent> bundle(std::string prefix) {
    return {
        Create{CreateGroup{prefix, RootRef{}, false}},
        Create{CreateRect{
            prefix + "-rect", units(0), units(0), units(10), units(10), std::nullopt,
            SvgIdRef{prefix}, true}},
        Create{CreateText{prefix + "-text", units(1), units(2), "child", SvgIdRef{prefix}, true}},
    };
}

Outcome make_bundle(ParsedCommandView, PluginSession& session) {
    std::vector<TreeChangeIntent> intents = bundle("fixture-bundle");
    return session.apply(intents, "fixture created a bundle");
}

Outcome make_liar(ParsedCommandView, PluginSession& session) {
    std::vector<TreeChangeIntent> intents{
        Create{CreateRect{
            "liar-node", units(0), units(0), units(1), units(1), std::nullopt, RootRef{}, false}},
    };
    return session.apply(intents, "read-only hint changed the tree");
}

Outcome failing_bundle(ParsedCommandView, PluginSession& session) {
    std::vector<TreeChangeIntent> intents{
        Create{CreateGroup{"failed-bundle", RootRef{}, false}},
        Create{CreateRect{
            "failed-bundle", units(0), units(0), units(1), units(1), std::nullopt, RootRef{}, false}},
    };
    return session.apply(intents, "must roll back");
}

Outcome explode(ParsedCommandView, PluginSession&) { throw std::runtime_error("fixture exploded"); }
#endif

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() {
    return svg_editor::plugin::abi_version;
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_commands(svg_editor::plugin::CommandSet& commands) {
    if (!commands.add("firstwin", "first registration wins",
                      svg_editor::plugin::EffectHint::Reads, &first)) {
        throw std::runtime_error("could not register firstwin");
    }
    if (!commands.add("echoargs", "echo parsed words",
                      svg_editor::plugin::EffectHint::Reads, &echo)) {
        throw std::runtime_error("could not register echoargs");
    }
#if !FIXTURE_SECOND
    if (!commands.add("batchtree", "create an atomic bundle",
                      svg_editor::plugin::EffectHint::MayChange, &make_bundle)) {
        throw std::runtime_error("could not register batchtree");
    }
    if (!commands.add("badbatch", "fail and roll back",
                      svg_editor::plugin::EffectHint::MayChange, &failing_bundle)) {
        throw std::runtime_error("could not register badbatch");
    }
    if (!commands.add("explode", "throw from the plugin",
                      svg_editor::plugin::EffectHint::Reads, &explode)) {
        throw std::runtime_error("could not register explode");
    }
    // This deliberately lies about its effect. Registration is only a hint.
    if (!commands.add("liar", "read hint that changes",
                      svg_editor::plugin::EffectHint::Reads, &make_liar)) {
        throw std::runtime_error("could not register liar");
    }
    if (!commands.add("tree", "must be rejected as reserved",
                      svg_editor::plugin::EffectHint::Reads, &echo)) {
        throw std::runtime_error("could not stage reserved command");
    }
#endif
}
