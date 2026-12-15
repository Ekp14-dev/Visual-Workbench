#pragma once

#include <Geode/Geode.hpp>
#include <Geode/utils/file.hpp>

#include <filesystem>
#include <string>
#include <string_view>

#if VWB_GEODE_MAJOR >= 6
#include <asp/fs/std.hpp>
#endif

namespace vwb::compat {

inline std::string pathToUtf8(std::filesystem::path const& path) {
    const auto value = path.u8string();
    return std::string(reinterpret_cast<char const*>(value.data()), value.size());
}

inline std::filesystem::path pathFromUtf8(std::string_view value) {
    if (value.empty()) return {};
    const auto* begin = reinterpret_cast<char8_t const*>(value.data());
    return std::filesystem::path(std::u8string(begin, begin + value.size()));
}

inline std::filesystem::path getModConfigDir() {
#if VWB_GEODE_MAJOR >= 6
    // asp::fs::Path::toStdPath returns an asp::fs::Result; do not propagate
    // a conversion failure into the mod's filesystem calls.
    return geode::Mod::get()->getConfigDir().toStdPath().unwrapOrDefault();
#else
    return geode::Mod::get()->getConfigDir();
#endif
}

inline bool openFolder(std::filesystem::path const& path) {
#if VWB_GEODE_MAJOR >= 6
    return geode::utils::file::openFolder(asp::fs::Path::fromStdPath(path));
#else
    return geode::utils::file::openFolder(path);
#endif
}

} // namespace vwb::compat
