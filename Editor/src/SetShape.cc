#include "SetShared.hh"

#include <utility>

namespace svg_editor::editor_set {

namespace {

template<typename Visitor>
bool visit_shape(Shape& shape, Visitor visitor) {
    return std::visit(visitor, shape.specific);
}

struct XVisitor {
    const LengthPercentage& value;
    bool operator()(Shape::Rect& shape) const {
        shape.x = value;
        return true;
    }
    bool operator()(Shape::Circle&) const { return false; }
    bool operator()(Shape::Ellipse&) const { return false; }
    bool operator()(Shape::Line&) const { return false; }
    bool operator()(Shape::Polygon&) const { return false; }
};

struct YVisitor {
    const LengthPercentage& value;
    bool operator()(Shape::Rect& shape) const {
        shape.y = value;
        return true;
    }
    bool operator()(Shape::Circle&) const { return false; }
    bool operator()(Shape::Ellipse&) const { return false; }
    bool operator()(Shape::Line&) const { return false; }
    bool operator()(Shape::Polygon&) const { return false; }
};

struct WVisitor {
    const LengthPercentage& value;
    bool operator()(Shape::Rect& shape) const {
        shape.w = value;
        return true;
    }
    bool operator()(Shape::Circle&) const { return false; }
    bool operator()(Shape::Ellipse&) const { return false; }
    bool operator()(Shape::Line&) const { return false; }
    bool operator()(Shape::Polygon&) const { return false; }
};

struct HVisitor {
    const LengthPercentage& value;
    bool operator()(Shape::Rect& shape) const {
        shape.h = value;
        return true;
    }
    bool operator()(Shape::Circle&) const { return false; }
    bool operator()(Shape::Ellipse&) const { return false; }
    bool operator()(Shape::Line&) const { return false; }
    bool operator()(Shape::Polygon&) const { return false; }
};

struct CxVisitor {
    const LengthPercentage& value;
    bool operator()(Shape::Rect&) const { return false; }
    bool operator()(Shape::Circle& shape) const {
        shape.cx = value;
        return true;
    }
    bool operator()(Shape::Ellipse& shape) const {
        shape.cx = value;
        return true;
    }
    bool operator()(Shape::Line&) const { return false; }
    bool operator()(Shape::Polygon&) const { return false; }
};

struct CyVisitor {
    const LengthPercentage& value;
    bool operator()(Shape::Rect&) const { return false; }
    bool operator()(Shape::Circle& shape) const {
        shape.cy = value;
        return true;
    }
    bool operator()(Shape::Ellipse& shape) const {
        shape.cy = value;
        return true;
    }
    bool operator()(Shape::Line&) const { return false; }
    bool operator()(Shape::Polygon&) const { return false; }
};

struct RVisitor {
    const LengthPercentage& value;
    bool operator()(Shape::Rect&) const { return false; }
    bool operator()(Shape::Circle& shape) const {
        shape.r = value;
        return true;
    }
    bool operator()(Shape::Ellipse&) const { return false; }
    bool operator()(Shape::Line&) const { return false; }
    bool operator()(Shape::Polygon&) const { return false; }
};

struct RxVisitor {
    const LengthPercentage& value;
    bool operator()(Shape::Rect&) const { return false; }
    bool operator()(Shape::Circle&) const { return false; }
    bool operator()(Shape::Ellipse& shape) const {
        shape.rx = value;
        return true;
    }
    bool operator()(Shape::Line&) const { return false; }
    bool operator()(Shape::Polygon&) const { return false; }
};

struct RyVisitor {
    const LengthPercentage& value;
    bool operator()(Shape::Rect&) const { return false; }
    bool operator()(Shape::Circle&) const { return false; }
    bool operator()(Shape::Ellipse& shape) const {
        shape.ry = value;
        return true;
    }
    bool operator()(Shape::Line&) const { return false; }
    bool operator()(Shape::Polygon&) const { return false; }
};

struct X1Visitor {
    const LengthPercentage& value;
    bool operator()(Shape::Rect&) const { return false; }
    bool operator()(Shape::Circle&) const { return false; }
    bool operator()(Shape::Ellipse&) const { return false; }
    bool operator()(Shape::Line& shape) const {
        shape.x1 = value;
        return true;
    }
    bool operator()(Shape::Polygon&) const { return false; }
};

struct Y1Visitor {
    const LengthPercentage& value;
    bool operator()(Shape::Rect&) const { return false; }
    bool operator()(Shape::Circle&) const { return false; }
    bool operator()(Shape::Ellipse&) const { return false; }
    bool operator()(Shape::Line& shape) const {
        shape.y1 = value;
        return true;
    }
    bool operator()(Shape::Polygon&) const { return false; }
};

struct X2Visitor {
    const LengthPercentage& value;
    bool operator()(Shape::Rect&) const { return false; }
    bool operator()(Shape::Circle&) const { return false; }
    bool operator()(Shape::Ellipse&) const { return false; }
    bool operator()(Shape::Line& shape) const {
        shape.x2 = value;
        return true;
    }
    bool operator()(Shape::Polygon&) const { return false; }
};

struct Y2Visitor {
    const LengthPercentage& value;
    bool operator()(Shape::Rect&) const { return false; }
    bool operator()(Shape::Circle&) const { return false; }
    bool operator()(Shape::Ellipse&) const { return false; }
    bool operator()(Shape::Line& shape) const {
        shape.y2 = value;
        return true;
    }
    bool operator()(Shape::Polygon&) const { return false; }
};

struct PointsVisitor {
    const std::vector<Shape::Point>& value;
    bool operator()(Shape::Rect&) const { return false; }
    bool operator()(Shape::Circle&) const { return false; }
    bool operator()(Shape::Ellipse&) const { return false; }
    bool operator()(Shape::Line&) const { return false; }
    bool operator()(Shape::Polygon& shape) const {
        shape.points = value;
        return true;
    }
};

}  // namespace

bool assign_x(Shape& shape, const LengthPercentage& value) {
    return visit_shape(shape, XVisitor{value});
}
bool assign_y(Shape& shape, const LengthPercentage& value) {
    return visit_shape(shape, YVisitor{value});
}
bool assign_w(Shape& shape, const LengthPercentage& value) {
    return visit_shape(shape, WVisitor{value});
}
bool assign_h(Shape& shape, const LengthPercentage& value) {
    return visit_shape(shape, HVisitor{value});
}
bool assign_cx(Shape& shape, const LengthPercentage& value) {
    return visit_shape(shape, CxVisitor{value});
}
bool assign_cy(Shape& shape, const LengthPercentage& value) {
    return visit_shape(shape, CyVisitor{value});
}
bool assign_r(Shape& shape, const LengthPercentage& value) {
    return visit_shape(shape, RVisitor{value});
}
bool assign_rx(Shape& shape, const LengthPercentage& value) {
    return visit_shape(shape, RxVisitor{value});
}
bool assign_ry(Shape& shape, const LengthPercentage& value) {
    return visit_shape(shape, RyVisitor{value});
}
bool assign_x1(Shape& shape, const LengthPercentage& value) {
    return visit_shape(shape, X1Visitor{value});
}
bool assign_y1(Shape& shape, const LengthPercentage& value) {
    return visit_shape(shape, Y1Visitor{value});
}
bool assign_x2(Shape& shape, const LengthPercentage& value) {
    return visit_shape(shape, X2Visitor{value});
}
bool assign_y2(Shape& shape, const LengthPercentage& value) {
    return visit_shape(shape, Y2Visitor{value});
}
bool assign_points(Shape& shape, const std::vector<Shape::Point>& value) {
    return visit_shape(shape, PointsVisitor{value});
}

}  // namespace svg_editor::editor_set
