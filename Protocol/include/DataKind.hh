#pragma once

#include <cctype>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// The durable discriminator carried by a plugin-defined group. A data-kind is the sole
// selector for a frontend type, so it is validated once at the plugin/IR boundary and
// passed through the backend as a closed value rather than an unchecked business string.
class DataKind {
public:
    [[nodiscard]] static std::optional<DataKind> parse(std::string value) {
        if (value.empty()) return std::nullopt;
        for (const char character : value) {
            const unsigned char byte = static_cast<unsigned char>(character);
            if (std::isalnum(byte) == 0 && character != '.' && character != '_' &&
                character != '-') {
                return std::nullopt;
            }
        }
        return DataKind{std::move(value)};
    }

    [[nodiscard]] const std::string& value() const noexcept { return value_; }
    [[nodiscard]] std::string_view view() const noexcept { return value_; }

    friend bool operator==(const DataKind&, const DataKind&) = default;

private:
    explicit DataKind(std::string value) : value_(std::move(value)) {}

    std::string value_;
};

struct DataKindHash {
    [[nodiscard]] std::size_t operator()(const DataKind& kind) const noexcept {
        return std::hash<std::string_view>{}(kind.view());
    }
};
