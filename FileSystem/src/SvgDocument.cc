#include "SvgDocument.hh"

#include <stdexcept>
#include <utility>

SvgNode::SvgNode() = default;

SvgNode SvgNode::element(std::string name) {
    if (name.empty()) throw std::logic_error("SvgNode: an element needs a name");
    SvgNode node;
    node.name_ = std::move(name);
    return node;
}

SvgNode SvgNode::text(std::string content) {
    SvgNode node;
    node.is_text_ = true;
    node.content_ = std::move(content);
    return node;
}

bool SvgNode::is_text() const { return is_text_; }

const std::string& SvgNode::name() const { return name_; }

const std::string& SvgNode::content() const { return content_; }

const std::vector<SvgAttribute>& SvgNode::attributes() const { return attributes_; }

const std::vector<SvgNode>& SvgNode::children() const { return children_; }

void SvgNode::add_attribute(std::string name, std::string value) {
    if (is_text_) throw std::logic_error("SvgNode: character data cannot have attributes");
    attributes_.push_back(SvgAttribute{std::move(name), std::move(value)});
}

void SvgNode::add_child(SvgNode child) {
    if (is_text_) throw std::logic_error("SvgNode: character data cannot have children");
    children_.push_back(std::move(child));
}
