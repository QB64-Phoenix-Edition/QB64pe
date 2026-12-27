//----------------------------------------------------------------------------------------------------------------------
// QB64-PE system emoji font lookup
//
// Windows and macOS always have the same emoji font at a known place. Linux distributions agree on neither the name nor
// the folder, so this looks for the usual names in all font folders there.
//----------------------------------------------------------------------------------------------------------------------

#include "libqb-common.h"

#include "system_emoji.h"

#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

#if !defined(QB64_WINDOWS) && !defined(QB64_MACOSX)
// Fonts that have their colors in a format that we can draw come first. Those of the user win over those of the system
static constexpr const char *FontNames[] = {
    "NotoColorEmoji.ttf",      "Noto-COLRv1.ttf",      "NotoColorEmoji-Regular.ttf", "NotoColorEmoji-COLRv1.ttf",
    "TwemojiMozilla.ttf",      "Twemoji.Mozilla.ttf",  "Twemoji.ttf",                "JoyPixels.ttf",
    "NotoEmoji-Regular.ttf",   "NotoEmoji[wght].ttf",  "NotoEmoji-Mono.ttf",         "Symbola.ttf",
    "Symbola_hint.ttf",
};

static std::vector<fs::path> GetFontFolders() {
    std::vector<fs::path> folders;
    auto home = std::getenv("HOME");
    auto dataHome = std::getenv("XDG_DATA_HOME");
    auto dataFolders = std::getenv("XDG_DATA_DIRS");

    if (dataHome && *dataHome)
        folders.push_back(fs::path(dataHome) / "fonts");
    if (home && *home) {
        folders.push_back(fs::path(home) / ".local/share/fonts");
        folders.push_back(fs::path(home) / ".fonts");
    }

    std::stringstream list(dataFolders && *dataFolders ? dataFolders : "");
    for (std::string folder; std::getline(list, folder, ':');) {
        if (!folder.empty())
            folders.push_back(fs::path(folder) / "fonts");
    }

    folders.push_back("/usr/local/share/fonts");
    folders.push_back("/usr/share/fonts");
    folders.push_back("/run/current-system/sw/share/X11/fonts"); // NixOS
    return folders;
}
#endif

std::vector<std::string> FontFindSystemEmoji() {
    std::vector<std::string> found;
    std::error_code ec;

#ifdef QB64_WINDOWS
    auto root = std::getenv("SystemRoot");
    fs::path path = fs::path(root && *root ? root : "C:\\Windows") / "Fonts" / "seguiemj.ttf";
    if (fs::is_regular_file(path, ec))
        found.push_back(path.string());
#elif defined(QB64_MACOSX)
    fs::path path = "/System/Library/Fonts/Apple Color Emoji.ttc";
    if (fs::is_regular_file(path, ec))
        found.push_back(path.string());
#else
    constexpr auto nameCount = sizeof(FontNames) / sizeof(*FontNames);
    std::vector<std::string> byName[nameCount];

    for (auto &folder : GetFontFolders()) {
        fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end;
        while (!ec && it != end) {
            auto name = it->path().filename().string();
            for (size_t i = 0; i < nameCount; i++) {
                std::error_code fileError;
                if (name == FontNames[i] && it->is_regular_file(fileError))
                    byName[i].push_back(it->path().string());
            }
            it.increment(ec);
        }
        ec.clear();
    }

    for (auto &paths : byName)
        found.insert(found.end(), paths.begin(), paths.end());
#endif

    return found;
}
