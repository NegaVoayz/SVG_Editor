#pragma once

#include <optional>
#include <tuple>
#include <type_traits>

#include "Intent.hh"
#include "Ir.hh"
#include "Outcome.hh"

namespace svg_editor::interpreter {

namespace intent_detail {

template<typename Intent>
using callback_type = Outcome (*)(void*, const Intent&);

template<typename State, typename Intent>
Outcome forward_to_state(void* context, const Intent& intent) {
    return static_cast<State*>(context)->execute(intent);
}

template<typename State>
std::optional<ir::Result> last_result_of(void* context) {
    return static_cast<State*>(context)->last_result();
}

template<typename State, typename... Intents>
concept StateCallbacks = (requires(State& state, const Intents& intent) {
    { state.execute(intent) } -> std::same_as<Outcome>;
} && ...);

}  // namespace intent_detail

template<typename List>
struct IntentServices;

template<typename... Intents>
struct IntentServices<intent::TypeList<Intents...>> {
    template<typename Intent>
    using callback = Outcome (*)(void*, const Intent&);
    using callbacks_type = std::tuple<callback<Intents>...>;

    void* context = nullptr;
    callbacks_type callbacks;
    mutable std::optional<Outcome> failure;

    template<typename Intent>
        requires intent::listed<Intent, intent::TypeList<Intents...>>
    Outcome execute(const Intent& intent) const {
        if (failure) return *failure;
        constexpr std::size_t index =
            intent::index_of<Intent>(
                static_cast<intent::TypeList<Intents...>*>(nullptr));
        Outcome outcome = std::get<index>(callbacks)(context, intent);
        if (!outcome.ok()) failure = outcome;
        return outcome;
    }
};

using ReadIntentFlow = IntentServices<intent::FlowReadActions>;

struct IntentFlow {
    IntentServices<intent::FlowActions> services;
    std::optional<ir::Result> (*last_result_callback)(void*) = nullptr;

    template<typename Intent>
        requires intent::listed<Intent, intent::FlowActions>
    Outcome execute(const Intent& intent) const {
        return services.execute(intent);
    }

    [[nodiscard]] std::optional<ir::Result> last_result() const {
        return last_result_callback(services.context);
    }
};

static_assert(!std::is_polymorphic_v<IntentServices<intent::FlowReadActions>>);
static_assert(!std::is_polymorphic_v<IntentServices<intent::FlowActions>>);
static_assert(!std::is_polymorphic_v<ReadIntentFlow>);
static_assert(!std::is_polymorphic_v<IntentFlow>);

template<typename State, typename... Intents>
    requires intent_detail::StateCallbacks<State, Intents...>
IntentServices<intent::TypeList<Intents...>> make_intent_services(
    State& state) {
    return IntentServices<intent::TypeList<Intents...>>{
        &state, std::tuple<intent_detail::callback_type<Intents>...>{
                    &intent_detail::forward_to_state<State, Intents>...},
        std::nullopt};
}

template<typename State, typename... Intents>
IntentServices<intent::TypeList<Intents...>> make_intent_services(
    State& state, intent::TypeList<Intents...>) {
    return make_intent_services<State, Intents...>(state);
}

template<typename State>
ReadIntentFlow make_read_intent_flow(State& state) {
    return make_intent_services(state, intent::FlowReadActions{});
}

template<typename State>
IntentFlow make_intent_flow(State& state) {
    return IntentFlow{
        make_intent_services(state, intent::FlowActions{}),
        &intent_detail::last_result_of<State>};
}

}  // namespace svg_editor::interpreter
