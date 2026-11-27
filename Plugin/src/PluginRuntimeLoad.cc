#include "PluginRuntime.hh"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <exception>
#include <filesystem>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace svg_editor::plugin {

namespace {

std::string lowercase(std::string value) {
    for (char& character : value) {
        character = static_cast<char>(
            std::tolower(static_cast<unsigned char>(character)));
    }
    return value;
}

#if defined(_WIN32)
template<typename Function>
Function function_pointer(HMODULE module, std::string_view name) {
    const FARPROC address = GetProcAddress(module, name.data());
    if (address == nullptr) return nullptr;
    static_assert(sizeof(Function) == sizeof(address),
                  "function pointers must fit a FARPROC");
    Function result{};
    std::memcpy(&result, &address, sizeof(result));
    return result;
}
#endif

std::vector<std::filesystem::path> plugin_files(
    const std::filesystem::path& directory, std::error_code& error) {
    std::vector<std::filesystem::path> files;
    for (std::filesystem::directory_iterator iterator{directory, error}, end;
         !error && iterator != end; iterator.increment(error)) {
        if (!iterator->is_regular_file(error)) continue;
        if (lowercase(iterator->path().extension().string()) == ".dll") {
            files.push_back(iterator->path());
        }
    }
    std::sort(files.begin(), files.end(),
              [](const auto& left, const auto& right) {
                  return lowercase(left.filename().string()) <
                         lowercase(right.filename().string());
              });
    return files;
}

#if defined(_WIN32)
using Registrations = std::tuple<
    RegisterFunction, RegisterDataFunction, RegisterOperationsFunction,
    RegisterBriefsFunction>;

std::optional<Registrations> registration_entry_points(HMODULE module) {
    Registrations registrations{
        function_pointer<RegisterFunction>(module, register_symbol),
        function_pointer<RegisterDataFunction>(module, register_data_symbol),
        function_pointer<RegisterOperationsFunction>(
            module, register_operations_symbol),
        function_pointer<RegisterBriefsFunction>(module, register_briefs_symbol),
    };
    const bool any = std::apply(
        [](const auto&... function) {
            return (static_cast<bool>(function) || ...);
        },
        registrations);
    if (!any) return std::nullopt;
    return registrations;
}
#endif

}  // namespace

void PluginRuntime::load(const std::filesystem::path& directory) {
    if (loaded_) return;
    loaded_ = true;

#if defined(_WIN32)
    std::error_code error;
    if (!std::filesystem::is_directory(directory, error)) return;
    const std::vector<std::filesystem::path> files =
        plugin_files(directory, error);
    if (error) {
        warnings_.push_back("cannot list plugin directory '" + directory.string() +
                            "': " + error.message());
        return;
    }

    for (const std::filesystem::path& path : files) {
        const HMODULE module = LoadLibraryExW(
            path.c_str(), nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
                LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (module == nullptr) {
            warnings_.push_back(path.filename().string() +
                                ": cannot load DLL (error " +
                                std::to_string(GetLastError()) + ")");
            continue;
        }

        const AbiVersionFunction version =
            function_pointer<AbiVersionFunction>(module, abi_version_symbol);
        if (version == nullptr) {
            warnings_.push_back(path.filename().string() + ": missing " +
                                std::string{abi_version_symbol});
            FreeLibrary(module);
            continue;
        }
        if (version() != abi_version) {
            warnings_.push_back(path.filename().string() + ": ABI version " +
                                std::to_string(version()) +
                                " does not match host version " +
                                std::to_string(abi_version));
            FreeLibrary(module);
            continue;
        }

        const std::optional<Registrations> entry_points =
            registration_entry_points(module);
        if (!entry_points) {
            warnings_.push_back(path.filename().string() +
                                ": no registration entry point");
            FreeLibrary(module);
            continue;
        }
        const bool registered = std::apply(
            [this, &path](auto... callback) {
                return load_registrations(callback..., path);
            },
            *entry_points);
        if (!registered) {
            FreeLibrary(module);
            continue;
        }
        modules_.push_back(NativeModule{module});
    }
#else
    static_cast<void>(directory);
#endif
}

}  // namespace svg_editor::plugin
