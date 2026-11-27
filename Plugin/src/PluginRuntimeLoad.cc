#include "PluginRuntime.hh"
#include "PluginConfig.hh"

#include <algorithm>
#include <array>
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

bool is_dll(const std::filesystem::path& path) {
    return lowercase(path.extension().string()) == ".dll";
}

bool candidate_file(const std::filesystem::directory_entry& entry,
                    std::error_code& error) {
    return entry.is_regular_file(error) && is_dll(entry.path());
}

bool more_entries(const std::error_code& error,
                  const std::filesystem::directory_iterator& iterator,
                  const std::filesystem::directory_iterator& end) {
    return !error && iterator != end;
}

std::vector<std::filesystem::path> plugin_files(
    const std::filesystem::path& directory, std::error_code& error) {
    std::vector<std::filesystem::path> files;
    for (std::filesystem::directory_iterator iterator{directory, error}, end;
         more_entries(error, iterator, end); iterator.increment(error)) {
        if (candidate_file(*iterator, error)) files.push_back(iterator->path());
    }
    std::sort(files.begin(), files.end(),
              [](const auto& left, const auto& right) {
                  return lowercase(left.filename().string()) <
                         lowercase(right.filename().string());
              });
    return files;
}

std::filesystem::path with_plugin_extension(std::filesystem::path path) {
    if (path.extension().empty()) path += ".dll";
    return path;
}

std::filesystem::path config_module_path(
    const std::filesystem::path& config_path, std::string_view module) {
    const std::filesystem::path named{module};
    const std::filesystem::path result =
        named.is_absolute() ? named : config_path.parent_path() / named;
    if (std::filesystem::exists(result)) return result;
    return with_plugin_extension(result);
}

#if defined(_WIN32)
using Registrations = std::tuple<
    RegisterFunction, RegisterDataFunction, RegisterOperationsFunction,
    RegisterBriefsFunction, ManifestFunction>;

std::optional<Registrations> registration_entry_points(HMODULE module) {
    Registrations registrations{
        function_pointer<RegisterFunction>(module, register_symbol),
        function_pointer<RegisterDataFunction>(module, register_data_symbol),
        function_pointer<RegisterOperationsFunction>(
            module, register_operations_symbol),
        function_pointer<RegisterBriefsFunction>(module, register_briefs_symbol),
        function_pointer<ManifestFunction>(module, manifest_symbol),
    };
    const std::array registrations_present{
        static_cast<bool>(std::get<0>(registrations)),
        static_cast<bool>(std::get<1>(registrations)),
        static_cast<bool>(std::get<2>(registrations)),
        static_cast<bool>(std::get<3>(registrations)),
    };
    const bool any = std::ranges::any_of(
        registrations_present, [](bool present) { return present; });
    if (!any) return std::nullopt;
    return registrations;
}
#endif

}  // namespace

bool PluginRuntime::load_module(const std::filesystem::path& path,
                                bool require_manifest) {
#if defined(_WIN32)
    const HMODULE module = LoadLibraryExW(
        path.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (module == nullptr) {
        warnings_.push_back(path.filename().string() +
                            ": cannot load DLL (error " +
                            std::to_string(GetLastError()) + ")");
        return false;
    }

    const AbiVersionFunction version =
        function_pointer<AbiVersionFunction>(module, abi_version_symbol);
    if (version == nullptr) {
        warnings_.push_back(path.filename().string() + ": missing " +
                            std::string{abi_version_symbol});
        FreeLibrary(module);
        return false;
    }
    if (version() != abi_version) {
        warnings_.push_back(path.filename().string() + ": ABI version " +
                            std::to_string(version()) +
                            " does not match host version " +
                            std::to_string(abi_version));
        FreeLibrary(module);
        return false;
    }

    const std::optional<Registrations> entry_points =
        registration_entry_points(module);
    if (!entry_points) {
        warnings_.push_back(path.filename().string() +
                            ": no registration entry point");
        FreeLibrary(module);
        return false;
    }
    if (require_manifest &&
        std::get<ManifestFunction>(*entry_points) == nullptr) {
        warnings_.push_back(path.filename().string() +
                            ": missing plugin manifest");
        FreeLibrary(module);
        return false;
    }
    const bool registered = std::apply(
        [this, &path, require_manifest](auto... callback) {
            return load_registrations(callback..., require_manifest, path);
        },
        *entry_points);
    if (!registered) {
        FreeLibrary(module);
        return false;
    }
    modules_.push_back(NativeModule{module});
    return true;
#else
    static_cast<void>(path);
    return false;
#endif
}

void PluginRuntime::unload_modules_after(std::size_t count) noexcept {
#if defined(_WIN32)
    for (std::size_t index = modules_.size(); index > count; --index) {
        if (modules_[index - 1].handle != nullptr) {
            FreeLibrary(static_cast<HMODULE>(modules_[index - 1].handle));
        }
    }
#else
    static_cast<void>(count);
#endif
    modules_.resize(count);
}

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

    for (const std::filesystem::path& path : files) load_module(path, false);
#else
    static_cast<void>(directory);
#endif
}

bool PluginRuntime::load_config(const std::filesystem::path& path) {
    if (loaded_) return true;
    const auto parsed = detail::read_plugin_config(path);
    if (!parsed) {
        warnings_.push_back("invalid plugin config: " + parsed.error());
        return false;
    }

    CommandSet saved_commands = commands_;
    auto saved_registration = interpreter_.registration_state();
    const std::size_t saved_modules = modules_.size();
    bool loaded = true;
    for (const detail::PluginConfigEntry& entry : *parsed) {
        if (!entry.enabled) continue;
        const std::filesystem::path module =
            config_module_path(path, entry.module);
        std::error_code error;
        if (!std::filesystem::is_regular_file(module, error)) {
            warnings_.push_back("plugin not found: " + entry.module);
            loaded = false;
            break;
        }
        if (!load_module(module, true)) {
            loaded = false;
            break;
        }
    }

    if (!loaded) {
        commands_ = std::move(saved_commands);
        interpreter_.publish_registration(std::move(saved_registration));
        unload_modules_after(saved_modules);
        warnings_.push_back("plugin config rejected");
        return false;
    }
    loaded_ = true;
    return true;
}

}  // namespace svg_editor::plugin
