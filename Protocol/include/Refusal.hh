#pragma once

#include <cstddef>
#include <string>
#include <variant>

#include "Event.hh"
#include "History.hh"
#include "NodeRef.hh"
#include "SVGNode.hh"
#include "SvgDiagnostic.hh"

// Why an instruction could not be carried out, as data. A refusal carries the handles and
// values a front end needs to say what went wrong; it never carries the sentence itself.
// That keeps the wording in the ui layer, where it can differ between a terminal and a
// graphical front end without either one having to parse the other's prose.
namespace fault {

struct NoDocument {};

struct MissingShape {
    NodeRef node;
};

struct MissingContainer {
    NodeRef node;
};

struct NotContainer {
    NodeRef node;
};

struct DuplicateId {
    std::string id;
};

struct InvalidId {
    std::string id;
};

struct ReservedId {
    std::string id;
};

struct DuplicateGroupMember {
    NodeRef node;
};

struct UnknownAttribute {
    std::string name;
};

struct CompositeMissingChild {
    event::NodeName composite;
    std::string child;
};

struct NegativeDimension {
    std::string attribute;
};

struct InvalidPoints {};

struct OpacityOutOfRange {
    float value;
};

struct NonPositiveCanvas {
    std::string attribute;
};

struct NonFiniteValue {
    std::string name;
};

struct CannotUngroupNonContainer {
    NodeRef node;
};

struct CannotUngroupComposite {
    NodeRef node;
};

struct CannotGroupIntoOwnDescendant {
    NodeRef node;
};

struct CannotAddToOwnDescendant {
    NodeRef node;
};

struct CannotGroupTopLevelContainer {
    std::string name;
};

struct CannotUngroupTopLevelContainer {
    std::string name;
};

struct ScaleFactorNotPositive {};

// A selector that cannot apply to the node the Editor resolved.
struct TransformHasNoScope {};

// A container with no descendants has nothing for a move or a scale to change. Editing
// its transform anyway would silently move whatever is inserted into it later.
struct EmptyContainer {
    std::string element;
    std::string svg_id;
};

struct NoDirectParams {};

struct RootCannotBeErased {};

struct RootHasNoSiblings {};

struct EmptyGroup {};

struct NothingToUndo {};

struct UndoAfterIo {};

struct NothingToRedo {};

struct UnknownCommit {
    CommitId commit;
};

struct NoRootElement {};

struct RootIsNotContainer {};

struct RootIsNotSvg {};

struct MissingSourcePath {};

struct CannotReadFile {
    std::string path;
};

struct CannotWriteFile {
    std::string path;
};

struct CannotReadDirectory {
    std::string path;
};

struct InvalidSvg {
    SvgDiagnostic diagnostic;
};

// Two values that have no exact sum: a percentage with a length, or lengths from the
// metric and imperial systems. The ui layer knows how to explain the difference.
struct IncompatibleLengths {
    LengthPercentage offset;
    LengthPercentage value;
};

struct TextCannotMove {};

struct TextCannotScale {};

// A lower layer refused something the Editor should have checked, or a Model invariant
// failed. It is still a refusal, but it has no user-facing detail to expose.
struct InternalError {};

// A plugin command refused in its own words. The plugin and message stay data so undo,
// diagnostics and another front end can present the same failure without parsing stdout.
struct PluginError {
    std::string plugin;
    std::string message;
};

}  // namespace fault

using Refusal = std::variant<fault::NoDocument, fault::MissingShape, fault::MissingContainer, fault::NotContainer,
                             fault::DuplicateId, fault::InvalidId, fault::ReservedId, fault::DuplicateGroupMember,
                             fault::UnknownAttribute, fault::CompositeMissingChild, fault::NegativeDimension,
                             fault::InvalidPoints,
                             fault::OpacityOutOfRange, fault::NonPositiveCanvas,
                             fault::NonFiniteValue,
                             fault::CannotUngroupNonContainer,
                             fault::CannotUngroupComposite,
                             fault::CannotGroupIntoOwnDescendant, fault::CannotAddToOwnDescendant,
                             fault::CannotGroupTopLevelContainer,
                             fault::CannotUngroupTopLevelContainer, fault::ScaleFactorNotPositive,
                             fault::TransformHasNoScope,
                             fault::EmptyContainer, fault::NoDirectParams,
                             fault::RootCannotBeErased, fault::RootHasNoSiblings, fault::EmptyGroup,
                             fault::NothingToUndo, fault::UndoAfterIo, fault::NothingToRedo, fault::UnknownCommit,
                             fault::NoRootElement,
                             fault::RootIsNotContainer, fault::RootIsNotSvg, fault::MissingSourcePath,
                             fault::CannotReadFile, fault::CannotWriteFile,
                             fault::CannotReadDirectory, fault::InvalidSvg,
                             fault::IncompatibleLengths,
                             fault::TextCannotMove, fault::TextCannotScale, fault::InternalError,
                             fault::PluginError>;
