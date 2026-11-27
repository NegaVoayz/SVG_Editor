#include <string>
#include <variant>

#include "DataKind.hh"
#include "Naming.hh"
#include "NodeRef.hh"
#include "Outcome.hh"
#include "Translations.hh"

Outcome Editor::handle(const SetModelKind& intent) {
    const std::expected<Id, Refusal> node = resolve(intent.node);
    if (!node) return refused(Kind::Change, node.error());

    Transaction& document = transaction();
    std::optional<Node> payload = document.node(*node);
    if (!payload || !std::holds_alternative<SVGNode>(*payload)) {
        return refused(Kind::Change,
                       fault::UnknownAttribute{std::string{SetModelKind::name}});
    }
    SVGNode& element = std::get<SVGNode>(*payload);
    if (!std::holds_alternative<Container>(element.data)) {
        return refused(Kind::Change,
                       fault::UnknownAttribute{std::string{SetModelKind::name}});
    }
    Container& container = std::get<Container>(element.data);
    if (!std::holds_alternative<Container::Group>(container.specific)) {
        return refused(Kind::Change,
                       fault::UnknownAttribute{std::string{SetModelKind::name}});
    }
    std::get<Container::Group>(container.specific).data_kind =
        intent.value.value();
    const event::NodeName node_name = name_of(document, *node);
    document.update(*node, std::move(*payload));
    return happened(Kind::Change,
                    event::AttributeSet{node_name,
                                        std::string{SetModelKind::name},
                                        intent.value.value()});
}
