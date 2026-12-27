//-----------------------------------------------------------------------------------------------------
//  QB64-PE filesystem related functions
//-----------------------------------------------------------------------------------------------------

#include "libqb-common.h"

#include "ascii.h"
#include "error_handle.h"
#include "filepath.h"
#include "filesystem.h"
#include "font.h"
#include "qbs.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#ifdef QB64_WINDOWS
#    include <shlobj.h>
#else
#    include <sys/statvfs.h>
#endif
#ifdef QB64_MACOSX
#    include <CoreFoundation/CoreFoundation.h>
#endif

#ifdef QB64_BACKSLASH_FILESYSTEM
#    define FS_PATH_SEPARATOR '\\'
#else
#    define FS_PATH_SEPARATOR '/'
#endif

#if (FILENAME_MAX > 4096)
#    define FS_PATHNAME_LENGTH_MAX FILENAME_MAX
#else
#    define FS_PATHNAME_LENGTH_MAX 4096
#endif

/// @brief This is a global variable that is set on startup and holds the directory that was current when the program was loaded
static qbs *g_startDir = nullptr;

/// @brief Gets the current working directory.
/// @return A qbs containing the current working directory or an empty string on error.
qbs *func__cwd() {
    if (is_error_pending()) {
        return qbs_new(0, 1);
    }

    qbs *qbsFinal;
    std::string path;

    path.resize(FILENAME_MAX, '\0');

    for (;;) {
        if (getcwd(&path[0], path.size())) {
            path.resize(strlen(path.c_str()));

            if (path.empty() || path.back() != FS_PATH_SEPARATOR) {
                path.append(1, FS_PATH_SEPARATOR);
            }

            qbsFinal = qbs_new(path.length(), 1);
            memcpy(qbsFinal->chr, &path[0], path.length());

            return qbsFinal;
        } else {
            if (errno == ERANGE) {
                path.resize(path.size() << 1, '\0'); // buffer size was not sufficient; try again with a larger buffer
            } else {
                break; // some other error occurred
            }
        }
    }

    qbsFinal = qbs_new(0, 1);
    error(QB_ERROR_INTERNAL_ERROR);

    return qbsFinal;
}

/// @brief Returns true if the specified directory exists.
/// @param path The directory to check for.
/// @return True if the directory exists.
bool FS_DirectoryExists(const char *path) {
#ifdef QB64_WINDOWS
    auto x = GetFileAttributesA(path);

    return x != INVALID_FILE_ATTRIBUTES && (x & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat info;

    return stat(path, &info) == 0 && S_ISDIR(info.st_mode);
#endif
}

/// @brief Known directories (primarily Windows based, but we'll do our best to emulate on other platforms)
enum class FS_KnownDirectory {
    HOME = 0,
    DESKTOP,
    DOCUMENTS,
    PICTURES,
    MUSIC,
    VIDEOS,
    DOWNLOAD,
    APP_DATA,
    LOCAL_APP_DATA,
    PROGRAM_DATA,
    SYSTEM_FONTS,
    USER_FONTS,
    TEMP,
    PROGRAM_FILES,
    PROGRAM_FILES_32,
};

#ifdef QB64_WINDOWS
/// @brief Returns the full path for a known directory.
/// @param kD Is a value from FS_KnownDirectory (above).
/// @return The full path that ends with the system path separator.
static std::string FS_GetKnownDirectory(FS_KnownDirectory kD) {
    std::string path(FS_PATHNAME_LENGTH_MAX, '\0'); // allocate something that is sufficiently large

    switch (kD) {
    case FS_KnownDirectory::DESKTOP: // %USERPROFILE%\OneDrive\Desktop
        SHGetFolderPathA(NULL, CSIDL_DESKTOPDIRECTORY | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]);
        break;

    case FS_KnownDirectory::DOCUMENTS: // %USERPROFILE%\OneDrive\Documents
        SHGetFolderPathA(NULL, CSIDL_MYDOCUMENTS | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]);
        break;

    case FS_KnownDirectory::PICTURES: // %USERPROFILE%\OneDrive\Pictures
        SHGetFolderPathA(NULL, CSIDL_MYPICTURES | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]);
        break;

    case FS_KnownDirectory::MUSIC: // %USERPROFILE%\Music
        SHGetFolderPathA(NULL, CSIDL_MYMUSIC | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]);
        break;

    case FS_KnownDirectory::VIDEOS: // %USERPROFILE%\Videos
        SHGetFolderPathA(NULL, CSIDL_MYVIDEO | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]);
        break;

    case FS_KnownDirectory::DOWNLOAD: // %USERPROFILE%\Downloads
        if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_PROFILE | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]))) {
            // XP & SHGetFolderPathA do not support the concept of a Downloads folder, however it can be constructed
            path.resize(strlen(path.c_str()));
            path.append("\\Downloads");
            mkdir(path.c_str());
            if (!FS_DirectoryExists(path.c_str()))
                path.clear();
        }
        break;

    case FS_KnownDirectory::APP_DATA: // %USERPROFILE%\AppData\Roaming
        SHGetFolderPathA(NULL, CSIDL_APPDATA | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]);
        break;

    case FS_KnownDirectory::LOCAL_APP_DATA: // %USERPROFILE%\AppData\Local
        SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]);
        break;

    case FS_KnownDirectory::PROGRAM_DATA: // %SystemDrive%\ProgramData
        SHGetFolderPathA(NULL, CSIDL_COMMON_APPDATA | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]);
        break;

    case FS_KnownDirectory::SYSTEM_FONTS: // %SystemRoot%\Fonts
        SHGetFolderPathA(NULL, CSIDL_FONTS | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]);
        break;

    case FS_KnownDirectory::USER_FONTS: // %USERPROFILE%\AppData\Local\Microsoft\Windows\Fonts
        if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]))) {
            path.resize(strlen(path.c_str()));
            path.append("\\Microsoft\\Windows\\Fonts");
            if (!FS_DirectoryExists(path.c_str()))
                path.clear();
        }
        break;

    case FS_KnownDirectory::TEMP: // %USERPROFILE%\AppData\Local\Temp
        GetTempPathA(path.size(), &path[0]);
        break;

    case FS_KnownDirectory::PROGRAM_FILES: // %SystemDrive%\Program Files
        SHGetFolderPathA(NULL, CSIDL_PROGRAM_FILES | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]);
        break;

    case FS_KnownDirectory::PROGRAM_FILES_32: // %SystemDrive%\Program Files (x86)
#    ifdef _WIN64
        SHGetFolderPathA(NULL, CSIDL_PROGRAM_FILESX86 | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]);
#    else
        SHGetFolderPathA(NULL, CSIDL_PROGRAM_FILES | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]);
#    endif
        break;

    case FS_KnownDirectory::HOME: // %USERPROFILE%
    default:
        SHGetFolderPathA(NULL, CSIDL_PROFILE | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0]);
    }

    // Check if we got anything at all
    if (!strlen(path.c_str())) {
        path.resize(FS_PATHNAME_LENGTH_MAX, '\0'); // just in case this was shrunk above

        if (FAILED(SHGetFolderPathA(NULL, CSIDL_PROFILE | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, &path[0])))
            path.assign(".\\"); // fallback to the current directory
    }

    // Add the trailing slash
    path.resize(strlen(path.c_str()));
    if (path.empty() || path.back() != FS_PATH_SEPARATOR) {
        path.append(1, FS_PATH_SEPARATOR);
    }

    return path;
}
#else
/// @brief Returns the full path for a known directory.
/// @param kD Is a value from FS_KnownDirectory (above).
/// @return The full path that ends with the system path separator.
static std::string FS_GetKnownDirectory(FS_KnownDirectory kD) {
    std::string path;
    auto envVar = getenv("HOME");

    switch (kD) {
    case FS_KnownDirectory::DESKTOP: // %USERPROFILE%\OneDrive\Desktop
        if (envVar) {
            path.assign(envVar);
            path.append("/Desktop");
            if (!FS_DirectoryExists(path.c_str()))
                path.clear();
        }
        break;

    case FS_KnownDirectory::DOCUMENTS: // %USERPROFILE%\OneDrive\Documents
        if (envVar) {
            path.assign(envVar);
            path.append("/Documents");
            if (!FS_DirectoryExists(path.c_str()))
                path.clear();
        }
        break;

    case FS_KnownDirectory::PICTURES: // %USERPROFILE%\OneDrive\Pictures
        if (envVar) {
            path.assign(envVar);
            path.append("/Pictures");
            if (!FS_DirectoryExists(path.c_str()))
                path.clear();
        }
        break;

    case FS_KnownDirectory::MUSIC: // %USERPROFILE%\Music
        if (envVar) {
            path.assign(envVar);
            path.append("/Music");
            if (!FS_DirectoryExists(path.c_str()))
                path.clear();
        }
        break;

    case FS_KnownDirectory::VIDEOS: // %USERPROFILE%\Videos
        if (envVar) {
            path.assign(envVar);
#    ifdef QB64_MACOSX
            path.append("/Movies");
#    else
            path.append("/Videos");
#    endif
            if (!FS_DirectoryExists(path.c_str()))
                path.clear();
        }
        break;

    case FS_KnownDirectory::DOWNLOAD: // %USERPROFILE%\Downloads
        if (envVar) {
            path.assign(envVar);
            path.append("/Downloads");
            if (!FS_DirectoryExists(path.c_str()))
                path.clear();
        }
        break;

    case FS_KnownDirectory::APP_DATA: // %USERPROFILE%\AppData\Roaming
        if (envVar) {
            path.assign(envVar);
            path.append("/.config");
            if (!FS_DirectoryExists(path.c_str()))
                path.clear();
        }
        break;

    case FS_KnownDirectory::LOCAL_APP_DATA: // %USERPROFILE%\AppData\Local
    case FS_KnownDirectory::PROGRAM_DATA:   // %SystemDrive%\ProgramData
        if (envVar) {
            path.assign(envVar);
            path.append("/.local/share");
            if (!FS_DirectoryExists(path.c_str()))
                path.clear();
        }
        break;

    case FS_KnownDirectory::SYSTEM_FONTS: // %SystemRoot%\Fonts
#    ifdef QB64_MACOSX
        path.assign("/System/Library/Fonts");
        if (!FS_DirectoryExists(path.c_str())) {
            path.assign("/Library/Fonts");
            if (!FS_DirectoryExists(path.c_str()))
                path.clear();
        }
#    else
        path.assign("/usr/share/fonts");
        if (!FS_DirectoryExists(path.c_str())) {
            path.assign("/usr/local/share/fonts");
            if (!FS_DirectoryExists(path.c_str()))
                path.clear();
        }
#    endif
        break;

    case FS_KnownDirectory::USER_FONTS: // %USERPROFILE%\AppData\Local\Microsoft\Windows\Fonts
        if (envVar) {
            path.assign(envVar);
#    ifdef QB64_MACOSX
            path.append("/Library/Fonts");
            if (!FS_DirectoryExists(path.c_str()))
                path.clear();
#    else
            path.append("/.local/share/fonts");
            if (!FS_DirectoryExists(path.c_str())) {
                path.assign(envVar);
                path.append("/.fonts");
                if (!FS_DirectoryExists(path.c_str()))
                    path.clear();
            }
#    endif
        }
        break;

    case FS_KnownDirectory::TEMP: // %USERPROFILE%\AppData\Local\Temp
        path.assign("/var/tmp");
        if (!FS_DirectoryExists(path.c_str())) {
            path.assign("/tmp");
            if (!FS_DirectoryExists(path.c_str()))
                path.clear();
        }
        break;

    case FS_KnownDirectory::PROGRAM_FILES:    // %SystemDrive%\Program Files
    case FS_KnownDirectory::PROGRAM_FILES_32: // %SystemDrive%\Program Files (x86)
#    ifdef QB64_MACOSX
        path.assign("/Applications");
#    else
        path.assign("/opt");
#    endif
        if (!FS_DirectoryExists(path.c_str()))
            path.clear();
        break;

    case FS_KnownDirectory::HOME: // %USERPROFILE%
    default:
        if (envVar)
            path.assign(envVar);
    }

    // Check if we got anything at all
    if (!strlen(path.c_str()))
        path.assign(envVar ? envVar : "./");

    // Add the trailing slash
    path.resize(strlen(path.c_str()));
    if (path.empty() || path.back() != FS_PATH_SEPARATOR) {
        path.append(1, FS_PATH_SEPARATOR);
    }

    return path;
}
#endif

/// @brief Returns common paths such as My Documents, My Pictures, My Music, Desktop.
/// @param qbsContext Is the directory type.
/// @return A qbs containing the directory or an empty string on error.
qbs *func__dir(qbs *qbsContext) {
    static constexpr std::pair<std::string_view, FS_KnownDirectory> kKnownDirMap[] = {
        {"TEXT", FS_KnownDirectory::DOCUMENTS},
        {"DOCUMENT", FS_KnownDirectory::DOCUMENTS},
        {"DOCUMENTS", FS_KnownDirectory::DOCUMENTS},
        {"MY DOCUMENTS", FS_KnownDirectory::DOCUMENTS},
        {"MUSIC", FS_KnownDirectory::MUSIC},
        {"AUDIO", FS_KnownDirectory::MUSIC},
        {"SOUND", FS_KnownDirectory::MUSIC},
        {"SOUNDS", FS_KnownDirectory::MUSIC},
        {"MY MUSIC", FS_KnownDirectory::MUSIC},
        {"PICTURE", FS_KnownDirectory::PICTURES},
        {"PICTURES", FS_KnownDirectory::PICTURES},
        {"IMAGE", FS_KnownDirectory::PICTURES},
        {"IMAGES", FS_KnownDirectory::PICTURES},
        {"MY PICTURES", FS_KnownDirectory::PICTURES},
        {"DCIM", FS_KnownDirectory::PICTURES},
        {"CAMERA", FS_KnownDirectory::PICTURES},
        {"CAMERA ROLL", FS_KnownDirectory::PICTURES},
        {"PHOTO", FS_KnownDirectory::PICTURES},
        {"PHOTOS", FS_KnownDirectory::PICTURES},
        {"MOVIE", FS_KnownDirectory::VIDEOS},
        {"MOVIES", FS_KnownDirectory::VIDEOS},
        {"VIDEO", FS_KnownDirectory::VIDEOS},
        {"VIDEOS", FS_KnownDirectory::VIDEOS},
        {"MY VIDEOS", FS_KnownDirectory::VIDEOS},
        {"DOWNLOAD", FS_KnownDirectory::DOWNLOAD},
        {"DOWNLOADS", FS_KnownDirectory::DOWNLOAD},
        {"DESKTOP", FS_KnownDirectory::DESKTOP},
        {"APPDATA", FS_KnownDirectory::APP_DATA},
        {"APPLICATION DATA", FS_KnownDirectory::APP_DATA},
        {"PROGRAM DATA", FS_KnownDirectory::APP_DATA},
        {"DATA", FS_KnownDirectory::APP_DATA},
        {"LOCALAPPDATA", FS_KnownDirectory::LOCAL_APP_DATA},
        {"LOCAL APPLICATION DATA", FS_KnownDirectory::LOCAL_APP_DATA},
        {"LOCAL PROGRAM DATA", FS_KnownDirectory::LOCAL_APP_DATA},
        {"LOCAL DATA", FS_KnownDirectory::LOCAL_APP_DATA},
        {"PROGRAMFILES", FS_KnownDirectory::PROGRAM_FILES},
        {"PROGRAM FILES", FS_KnownDirectory::PROGRAM_FILES},
        {"PROGRAMFILESX86", FS_KnownDirectory::PROGRAM_FILES_32},
        {"PROGRAMFILES X86", FS_KnownDirectory::PROGRAM_FILES_32},
        {"PROGRAM FILES X86", FS_KnownDirectory::PROGRAM_FILES_32},
        {"PROGRAM FILES 86", FS_KnownDirectory::PROGRAM_FILES_32},
        {"PROGRAM FILES (X86)", FS_KnownDirectory::PROGRAM_FILES_32},
        {"PROGRAMFILES (X86)", FS_KnownDirectory::PROGRAM_FILES_32},
        {"PROGRAM FILES(X86)", FS_KnownDirectory::PROGRAM_FILES_32},
        {"PROGRAMFILES(X86)", FS_KnownDirectory::PROGRAM_FILES_32},
        {"TMP", FS_KnownDirectory::TEMP},
        {"TEMP", FS_KnownDirectory::TEMP},
        {"TEMP FILES", FS_KnownDirectory::TEMP},
        {"HOME", FS_KnownDirectory::HOME},
        {"USER", FS_KnownDirectory::HOME},
        {"PROFILE", FS_KnownDirectory::HOME},
        {"USERPROFILE", FS_KnownDirectory::HOME},
        {"USER PROFILE", FS_KnownDirectory::HOME},
        {"FONT", FS_KnownDirectory::SYSTEM_FONTS},
        {"FONTS", FS_KnownDirectory::SYSTEM_FONTS},
        {"USERFONT", FS_KnownDirectory::USER_FONTS},
        {"USER FONT", FS_KnownDirectory::USER_FONTS},
        {"USERFONTS", FS_KnownDirectory::USER_FONTS},
        {"USER FONTS", FS_KnownDirectory::USER_FONTS},
        {"PROGRAMDATA", FS_KnownDirectory::PROGRAM_DATA},
        {"COMMON PROGRAM DATA", FS_KnownDirectory::PROGRAM_DATA},
    };

    const auto context = LibQB::QBS::ToStringView(qbsContext);
    auto knownDir = FS_KnownDirectory::DESKTOP; // anything else defaults to the desktop where the user can easily see stuff

    for (const auto &[name, dir] : kKnownDirMap) {
        if (LibQB::ASCII::StringEqualsIgnoreCase(context, name)) {
            knownDir = dir;
            break;
        }
    }

    const auto path = FS_GetKnownDirectory(knownDir);
    auto qbsFinal = qbs_new(path.length(), 1);
    memcpy(qbsFinal->chr, &path[0], path.length());

    return qbsFinal;
}

/// @brief Returns true if a directory specified exists.
/// @param path The directory path.
/// @return True if the directory exists.
int32_t func__direxists(qbs *path) {
    std::string pathName(reinterpret_cast<char *>(path->chr), path->len);

    return FS_DirectoryExists(filepath_fix_directory(pathName)) ? QB_TRUE : QB_FALSE;
}

/// @brief Returns true if a file specified exists.
/// @param path The file path to check for.
/// @return True if the file exists.
bool FS_FileExists(const char *path) {
#ifdef QB64_WINDOWS
    auto x = GetFileAttributesA(path);

    return x != INVALID_FILE_ATTRIBUTES && !(x & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat info;

    return stat(path, &info) == 0 && S_ISREG(info.st_mode);
#endif
}

/// @brief Returns true if a file specified exists.
/// @param path The file path to check for.
/// @return True if the file exists.
int32_t func__fileexists(qbs *path) {
    std::string pathName(reinterpret_cast<char *>(path->chr), path->len);

    return FS_FileExists(filepath_fix_directory(pathName)) ? QB_TRUE : QB_FALSE;
}

/// @brief Returns the size of a file in bytes.
/// @param path The file path to get the size of.
/// @return The file size in bytes, or 0 on error.
uint64_t func__filelen(qbs *path) {
    if (is_error_pending()) {
        return 0;
    }

    if (path->len == 0) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return 0;
    }

    std::string pathName(reinterpret_cast<char *>(path->chr), path->len);
    filepath_fix_directory(pathName);

    std::filesystem::path fsPath(pathName);

    std::error_code ec;
    auto size = std::filesystem::file_size(fsPath, ec);

    if (!ec) {
        return static_cast<uint64_t>(size);
    }

    if (ec == std::errc::no_such_file_or_directory) {
        error(QB_ERROR_FILE_NOT_FOUND);
    } else if (ec == std::errc::permission_denied) {
        error(QB_ERROR_PERMISSION_DENIED);
    } else if (ec == std::errc::not_a_directory) {
        error(QB_ERROR_PATH_NOT_FOUND);
    } else if (ec == std::errc::too_many_files_open || ec == std::errc::too_many_files_open_in_system) {
        error(QB_ERROR_TOO_MANY_FILES);
    } else {
        error(QB_ERROR_PATH_FILE_ACCESS_ERROR);
    }

    return 0;
}

/// @brief Returns the attributes of a file or directory as a bitmask.
/// @param path The file/directory path to get attributes for.
/// @return Attribute bitmask (sum of attribute values), or 0 on error.
/// Attribute values (VBA-compatible):
/// 0  = Normal
/// 1  = Read-only
/// 2  = Hidden
/// 4  = System
/// 16 = Directory
/// 32 = Archive
/// 64 = Symlink / Junction
int32_t func__getattr(qbs *path) {
    if (is_error_pending()) {
        return 0;
    }

    if (path->len == 0) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return 0;
    }

    std::string pathName(reinterpret_cast<char *>(path->chr), path->len);
    filepath_fix_directory(pathName);

    std::filesystem::path fsPath(pathName);

    std::error_code ec;
    auto status = std::filesystem::status(fsPath, ec);

    if (ec) {
        if (ec == std::errc::no_such_file_or_directory) {
            error(QB_ERROR_FILE_NOT_FOUND);
        } else if (ec == std::errc::permission_denied) {
            error(QB_ERROR_PERMISSION_DENIED);
        } else if (ec == std::errc::not_a_directory) {
            error(QB_ERROR_PATH_NOT_FOUND);
        } else {
            error(QB_ERROR_PATH_FILE_ACCESS_ERROR);
        }

        return 0;
    }

    int32_t attributes = 0;

#ifdef QB64_WINDOWS

    DWORD winAttrs = GetFileAttributesA(pathName.c_str());

    if (winAttrs == INVALID_FILE_ATTRIBUTES) {
        error(QB_ERROR_PATH_FILE_ACCESS_ERROR);
        return 0;
    }

    if (winAttrs & FILE_ATTRIBUTE_READONLY) {
        attributes |= 1;
    }

    if (winAttrs & FILE_ATTRIBUTE_HIDDEN) {
        attributes |= 2;
    }

    if (winAttrs & FILE_ATTRIBUTE_SYSTEM) {
        attributes |= 4;
    }

    if (winAttrs & FILE_ATTRIBUTE_DIRECTORY) {
        attributes |= 16;
    }

    if (winAttrs & FILE_ATTRIBUTE_ARCHIVE) {
        attributes |= 32;
    }

    // Symlink, junction, mount point, etc.
    if (winAttrs & FILE_ATTRIBUTE_REPARSE_POINT) {
        attributes |= 64;
    }

#else

    if (std::filesystem::is_directory(status)) {
        attributes |= 16;
    }

    auto perms = status.permissions();

    if ((perms & std::filesystem::perms::owner_write) == std::filesystem::perms::none) {
        attributes |= 1;
    }

    // Unix hidden-file convention
    std::string filename = fsPath.filename().string();

    if (!filename.empty() && filename[0] == '.') {
        attributes |= 2;
    }

    // Symbolic link detection
    auto symlinkStatus = std::filesystem::symlink_status(fsPath, ec);

    if (!ec && std::filesystem::is_symlink(symlinkStatus)) {
        attributes |= 64;
    }

#endif

    return attributes;
}

/// @brief Returns the date and time when a file was last modified.
/// @param path The file path to get the modification date/time for.
/// @return A qbs containing the date/time in format "mm-dd-yyyy hh:mm:ss", or empty string on error.
qbs *func__filedatetime(qbs *path) {
    if (is_error_pending()) {
        return qbs_new(0, 1);
    }

    if (path->len == 0) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return qbs_new(0, 1);
    }

    std::string pathName(reinterpret_cast<char *>(path->chr), path->len);
    filepath_fix_directory(pathName);

    std::filesystem::path fsPath(pathName);

    std::error_code ec;
    auto ftime = std::filesystem::last_write_time(fsPath, ec);

    if (ec) {
        if (ec == std::errc::no_such_file_or_directory) {
            error(QB_ERROR_FILE_NOT_FOUND);
        } else if (ec == std::errc::permission_denied) {
            error(QB_ERROR_PERMISSION_DENIED);
        } else if (ec == std::errc::not_a_directory) {
            error(QB_ERROR_PATH_NOT_FOUND);
        } else {
            error(QB_ERROR_PATH_FILE_ACCESS_ERROR);
        }

        return qbs_new(0, 1);
    }

    auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(ftime - std::filesystem::file_time_type::clock::now() +
                                                                                  std::chrono::system_clock::now());

    auto cftime = std::chrono::system_clock::to_time_t(sctp);

    struct tm localTime{};

#ifdef QB64_WINDOWS
    if (localtime_s(&localTime, &cftime) != 0) {
        error(QB_ERROR_INTERNAL_ERROR);
        return qbs_new(0, 1);
    }
#else
    if (localtime_r(&cftime, &localTime) == nullptr) {
        error(QB_ERROR_INTERNAL_ERROR);
        return qbs_new(0, 1);
    }
#endif

    // "mm-dd-yyyy hh:mm:ss"
    auto str = qbs_new(19, 1);

    str->chr[2] = '-';
    str->chr[5] = '-';
    str->chr[10] = ' ';
    str->chr[13] = ':';
    str->chr[16] = ':';

    int32_t x;
    int32_t i;

    // Month
    x = localTime.tm_mon + 1;
    i = 0;
    str->chr[i] = x / 10 + '0';
    str->chr[i + 1] = x % 10 + '0';

    // Day
    x = localTime.tm_mday;
    i = 3;
    str->chr[i] = x / 10 + '0';
    str->chr[i + 1] = x % 10 + '0';

    // Year
    x = localTime.tm_year + 1900;
    i = 6;
    str->chr[i] = (x / 1000) + '0';
    str->chr[i + 1] = ((x / 100) % 10) + '0';
    str->chr[i + 2] = ((x / 10) % 10) + '0';
    str->chr[i + 3] = (x % 10) + '0';

    // Hour
    x = localTime.tm_hour;
    i = 11;
    str->chr[i] = x / 10 + '0';
    str->chr[i + 1] = x % 10 + '0';

    // Minute
    x = localTime.tm_min;
    i = 14;
    str->chr[i] = x / 10 + '0';
    str->chr[i + 1] = x % 10 + '0';

    // Second
    x = localTime.tm_sec;
    i = 17;
    str->chr[i] = x / 10 + '0';
    str->chr[i + 1] = x % 10 + '0';

    return str;
}

/// @brief Saves the current directory as the startup directory.
void FS_SaveStartDirectory() {
    if (!g_startDir) {
        g_startDir = qbs_new(0, 0);
        qbs_set(g_startDir, func__cwd());
    }
}

#ifdef QB64_MACOSX
/// @brief Returns the directory a program inside of an application bundle asked to start in.
/// This is controlled by the QB64PEWorkingDir key in the Info.plist of the bundle:
///   "parent"    is the directory containing the bundle, where an unbundled executable would have been.
///   "resources" is Contents/Resources inside of the bundle.
/// @return The directory, or an empty string if not running from a bundle or if the key is not present.
std::string FS_GetMacBundleWorkingDirectory() {
    std::string directory;

    auto bundle = CFBundleGetMainBundle();
    if (bundle == nullptr) {
        return directory;
    }

    auto value = CFBundleGetValueForInfoDictionaryKey(bundle, CFSTR("QB64PEWorkingDir"));
    if (value == nullptr || CFGetTypeID(value) != CFStringGetTypeID()) {
        return directory;
    }

    auto mode = static_cast<CFStringRef>(value);
    CFURLRef url = nullptr;

    if (CFStringCompare(mode, CFSTR("parent"), 0) == kCFCompareEqualTo) {
        auto bundleUrl = CFBundleCopyBundleURL(bundle);
        if (bundleUrl != nullptr) {
            url = CFURLCreateCopyDeletingLastPathComponent(kCFAllocatorDefault, bundleUrl);
            CFRelease(bundleUrl);
        }
    } else if (CFStringCompare(mode, CFSTR("resources"), 0) == kCFCompareEqualTo) {
        url = CFBundleCopyResourcesDirectoryURL(bundle);
    }

    if (url != nullptr) {
        char path[FS_PATHNAME_LENGTH_MAX];
        if (CFURLGetFileSystemRepresentation(url, true, reinterpret_cast<UInt8 *>(path), sizeof(path))) {
            directory = path;
        }
        CFRelease(url);
    }

    return directory;
}
#endif

/// @brief Return the startup directory.
/// @return A qbs containing the directory path.
qbs *func__startdir() {
    if (g_startDir) {
        return qbs_set(qbs_new(0, 1), g_startDir);
    }

    return qbs_new(0, 1);
}

/// @brief Changes the current directory.
/// @param str The directory path to change to.
void sub_chdir(qbs *str) {
    if (is_error_pending()) {
        return;
    }

    std::string pathName(reinterpret_cast<char *>(str->chr), str->len);

    if (chdir(filepath_fix_directory(pathName)) == -1)
        error(QB_ERROR_PATH_NOT_FOUND); // assume errno == ENOENT; path not found
}

/// @brief Checks if s is an empty string (either NULL or zero length).
/// @param s A null-terminated string or NULL.
/// @return False is we have a valid string > length 0.
static inline bool FS_IsStringEmpty(const char *s) {
    return s == nullptr || s[0] == '\0';
}

/// @brief This is a basic pattern matching function used by FS_GetDirectoryEntryName().
/// @param fileSpec The pattern to match.
/// @param fileName The filename to match.
/// @return True if it is a match, false otherwise.
static inline bool FS_IsPatternMatching(const char *fileSpec, const char *fileName) {
    auto spec = fileSpec;
    auto name = fileName;
    const char *any = nullptr;

    while (*spec || *name) {
        switch (*spec) {
        case '*': // handle wildcard '*' character
            any = spec;
            spec++;
#ifdef QB64_WINDOWS
            while (*name && LibQB::ASCII::ToUpper(*spec) != LibQB::ASCII::ToUpper(*name))
#else
            while (*name && *spec != *name)
#endif
                name++;
            break;

        case '?': // handle wildcard '?' character
            spec++;
            if (*name)
                name++;
            break;

        default: // compare non-wildcard characters
#ifdef QB64_WINDOWS
            if (LibQB::ASCII::ToUpper(*spec) != LibQB::ASCII::ToUpper(*name))
#else
            if (*spec != *name)
#endif
            {
                if (any && *name)
                    spec = any;
                else
                    return false;
            } else {
                spec++;
                name++;
            }
            break;
        }
    }

    return true;
}

/// @brief Returns true if fileSpec has any wildcards.
/// @param fileSpec The string to check.
/// @return True if * or ? are found.
static inline bool FS_HasPattern(const char *fileSpec) {
    return fileSpec != nullptr && (strchr(fileSpec, '*') || strchr(fileSpec, '?'));
}

struct DirectoryContext {
    DIR *directory;
    char pattern[FS_PATHNAME_LENGTH_MAX];
    char entry[FS_PATHNAME_LENGTH_MAX];

    DirectoryContext() : directory(nullptr) {
        pattern[0] = '\0';
        entry[0] = '\0';
    }

    ~DirectoryContext() {
        if (directory)
            closedir(directory);
    }
};

/// @brief An MS BASIC PDS DIR$ style function.
/// @param ctx The directory context.
/// @param fileSpec This can be a path with wildcard for the final level (i.e. C:/Windows/*.* or /usr/lib/* etc.).
/// @return Returns a file or directory name matching fileSpec or an empty string when there is nothing left.
static const char *FS_GetDirectoryEntryName(DirectoryContext *ctx, const char *fileSpec) {
    ctx->entry[0] = '\0'; // set to an empty string

    if (!FS_IsStringEmpty(fileSpec)) {
        // We got a filespec. Check if we have one already going and if so, close it
        if (ctx->directory) {
            closedir(ctx->directory);
            ctx->directory = nullptr;
        }

        char dirName[FS_PATHNAME_LENGTH_MAX]; // we only need this for opendir()

        if (FS_HasPattern(fileSpec)) {
            // We have a pattern. Check if we have a path in it
            auto p = strrchr(fileSpec, '/'); // try *nix style separator
#ifdef QB64_WINDOWS
            if (!p)
                p = strrchr(fileSpec, '\\'); // try windows style separator
#endif

            if (p) {
                // Split the path and the filespec
                strncpy(ctx->pattern, p + 1, FS_PATHNAME_LENGTH_MAX);
                ctx->pattern[FS_PATHNAME_LENGTH_MAX - 1] = '\0';
                auto len = std::min<size_t>((p - fileSpec) + 1, FS_PATHNAME_LENGTH_MAX - 1);
                memcpy(dirName, fileSpec, len);
                dirName[len] = '\0';
            } else {
                // No path. Use the current path
                strncpy(ctx->pattern, fileSpec, FS_PATHNAME_LENGTH_MAX);
                ctx->pattern[FS_PATHNAME_LENGTH_MAX - 1] = '\0';
                strcpy(dirName, "./");
            }
        } else {
            // No pattern. Check if this is a file and simply return the name if it exists
            if (FS_FileExists(fileSpec)) {
                strncpy(ctx->entry, filepath_get_filename(fileSpec), FS_PATHNAME_LENGTH_MAX);
                ctx->entry[FS_PATHNAME_LENGTH_MAX - 1] = '\0';

                return ctx->entry;
            }

            // Else, We'll just assume it's a directory
            strncpy(dirName, fileSpec, FS_PATHNAME_LENGTH_MAX);
            dirName[FS_PATHNAME_LENGTH_MAX - 1] = '\0';
            strcpy(ctx->pattern, "*");
        }

        ctx->directory = opendir(dirName);
    }

    if (ctx->directory) {
        for (;;) {
            auto pDirent = readdir(ctx->directory);
            if (!pDirent) {
                closedir(ctx->directory);
                ctx->directory = nullptr;

                break;
            }

            if (FS_IsPatternMatching(ctx->pattern, pDirent->d_name)) {
                strncpy(ctx->entry, pDirent->d_name, FS_PATHNAME_LENGTH_MAX);
                ctx->entry[FS_PATHNAME_LENGTH_MAX - 1] = '\0';

                break;
            }
        }
    }

    return ctx->entry;
}

/// @brief This mimics MS BASIC PDS 7.1 & VBDOS 1.0 DIR$() function.
/// @param qbsFileSpec This can be a path with wildcard for the final level (i.e. C:/Windows/*.* or /usr/lib/* etc.).
/// @param passed Flags for optional parameters.
/// @return Returns a qbs with the directory entry name or an empty string if there are no more entries.
qbs *func__files(qbs *qbsFileSpec, int32_t passed) {
    static DirectoryContext directoryContext;
    static std::string directory;

    if (is_error_pending()) {
        return qbs_new(0, 1);
    }

    std::string pathName;
    const char *entry;
    qbs *qbsFinal;

    // Check if fresh arguments were passed and we need to begin a new session
    if (passed) {
        std::string fileSpec(reinterpret_cast<char *>(qbsFileSpec->chr), qbsFileSpec->len);

        if (fileSpec.empty())
            fileSpec = "*";

        if (FS_DirectoryExists(filepath_fix_directory(fileSpec))) {
            directory = fileSpec;
        } else {
            filepath_split(fileSpec, directory, pathName); // split the file path
            if (directory.empty())
                directory = "./";
        }

        entry = FS_GetDirectoryEntryName(&directoryContext, fileSpec.c_str());
    } else {
        // Check if we've been called the first time without a filespec
        if (directory.empty()) {
            // This is per MS BASIC PDS 7.1 and VBDOS 1.0 behavior
            qbsFinal = qbs_new(0, 1);
            error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
            return qbsFinal;
        }

        entry = FS_GetDirectoryEntryName(&directoryContext, nullptr); // get the next entry
    }

    filepath_join(pathName, directory, entry);
    auto size = strlen(entry);

    if (size && FS_DirectoryExists(pathName.c_str())) {
        // Add a trailing slash if it is a directory
        qbsFinal = qbs_new(size + 1, 1);
        memcpy(qbsFinal->chr, entry, size);
        qbsFinal->chr[size] = FS_PATH_SEPARATOR;
    } else {
        qbsFinal = qbs_new(size, 1);
        memcpy(qbsFinal->chr, entry, size);
    }

    if (!size)
        directory.clear(); // clear the directory string since we are done with the session

    return qbsFinal;
}

/// @brief Returns the free volume space for a given directory.
/// @param path A directory that resides on the volume we want the free space for.
/// @return The free space in bytes.
static uint64_t FS_GetFreeDiskSpace(const char *path) {
#ifdef QB64_WINDOWS
    ULARGE_INTEGER freeBytesAvailable;
    ULARGE_INTEGER totalNumberOfBytes;
    ULARGE_INTEGER totalNumberOfFreeBytes;

    if (GetDiskFreeSpaceExA(path, &freeBytesAvailable, &totalNumberOfBytes, &totalNumberOfFreeBytes))
        return totalNumberOfFreeBytes.QuadPart;
#else
    struct statvfs stat;

    if (statvfs(path, &stat) == 0)
        return static_cast<uint64_t>(stat.f_bsize) * stat.f_bfree;
#endif

    return 0; // zero if something failed
}

/// @brief Gets the fully qualified name (FQN).
/// @param path The path name to get the FQN for.
/// @return The FQN.
static std::string FS_GetFQN(const char *path) {
    std::string FQN = path; // fallback

#ifdef QB64_WINDOWS
    DWORD size = GetFullPathNameA(path, 0, nullptr, nullptr); // get the required buffer size

    if (size) {
        FQN.resize(size);
        if (GetFullPathNameA(path, size, &FQN[0], nullptr))
            FQN.resize(size - 1); // resize to exclude the null terminator
    }
#else
    char *result = realpath(path, nullptr);
    if (result) {
        FQN = result;
        free(result); // cleanup memory allocated by realpath
    }
#endif

    if (FS_DirectoryExists(FQN.c_str()) && FQN.back() != FS_PATH_SEPARATOR)
        FQN.append(1, FS_PATH_SEPARATOR);

    return FQN;
}

/// @brief Gets the fully qualified name (FQN).
/// @param qbsPathName The path name to get the FQN for.
/// @return The FQN.
qbs *func__fullpath(qbs *qbsPathName) {
    if (is_error_pending() || !qbsPathName->len) {
        return qbs_new(0, 1);
    }

    std::string pathName(reinterpret_cast<char *>(qbsPathName->chr), qbsPathName->len);
    filepath_fix_directory(pathName);

    qbs *temp;

    if (!FS_DirectoryExists(pathName.c_str()) && !FS_FileExists(pathName.c_str())) {
        // Path not found
        error(QB_ERROR_PATH_NOT_FOUND);
        temp = qbs_new(0, 1);
        return temp;
    }

    pathName = FS_GetFQN(pathName.c_str());
    temp = qbs_new(pathName.size(), 1);
    memcpy(temp->chr, &pathName[0], pathName.size());

    return temp;
}

/// @brief Gets the short name for a file / directory (if possible).
/// @param path The file / directory to get the short name for.
/// @return The short name.
static std::string FS_GetShortName(const char *path) {
#ifdef QB64_WINDOWS
    DWORD size = GetShortPathNameA(path, nullptr, 0); // get the required buffer size

    if (size) {
        std::string shortPath;
        shortPath.resize(size);
        if (GetShortPathNameA(path, &shortPath[0], size)) {
            shortPath.resize(size - 1); // resize to exclude the null terminator
            return shortPath;
        }
    }
#endif

    return path; // return the path as-is for *nix or if GetShortPathNameA failed
}

/// @brief Prints a list of files in the current directory using a file specification.
/// @param str Is a string containing a path (it can include wildcards).
/// @param passed Optional parameters.
void sub_files(qbs *str, int32_t passed) {
    static qbs *strz = nullptr;

    if (is_error_pending()) {
        return;
    }

    if (!strz) {
        strz = qbs_new(0, 0);
    }

    std::string fileSpec, directory, pathName;

    if (passed && str->len) {
        fileSpec.assign(reinterpret_cast<char *>(str->chr), str->len);

        if (FS_DirectoryExists(filepath_fix_directory(fileSpec))) {
            directory = FS_GetFQN(fileSpec.c_str());
        } else {
            std::string d;
            filepath_split(fileSpec, d, pathName);
            if (d.empty())
                d = "./"; // default to the current directory if one is not specified

            directory = FS_GetFQN(d.c_str());
        }
    } else {
        fileSpec = "./";
        directory = FS_GetFQN(fileSpec.c_str());
    }

    if (directory.empty()) {
        // Invalid filespec
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }

    std::string shortName = FS_GetShortName(directory.c_str());

    // Print the path
    qbs_set(strz, qbs_new_txt_len(shortName.c_str(), shortName.size()));
    qbs_print(strz, 1);

    auto directoryContext = std::make_unique<DirectoryContext>();
    auto entry = FS_GetDirectoryEntryName(directoryContext.get(), fileSpec.c_str()); // get the first entry
    filepath_join(pathName, directory, entry);

    if (FS_IsStringEmpty(entry)) {
        // File not found
        error(QB_ERROR_FILE_NOT_FOUND);
        return;
    }

    // Print directory entries
    do {
        fileSpec = FS_GetShortName(pathName.c_str()); // we do not need fileSpec anymore
        filepath_split(fileSpec, directory, shortName);
        qbs_set(strz, qbs_new_txt_len(shortName.c_str(), shortName.size()));

        if (strz->len < 12) {
            // Padding required
            qbs_set(strz, qbs_add(strz, func_space(12 - strz->len)));
            for (auto i = 0; i < 12; i++) {
                if (strz->chr[i] == 46) {
                    memmove(&strz->chr[8], &strz->chr[i], 4);
                    memset(&strz->chr[i], 32, 8 - i);
                    break;
                }
            }
        }

        if (FS_DirectoryExists(pathName.c_str()))
            qbs_set(strz, qbs_add(strz, qbs_new_txt_len("<DIR> ", 6)));
        else
            qbs_set(strz, qbs_add(strz, func_space(6)));

        makefit(strz);
        qbs_print(strz, 0);

        entry = FS_GetDirectoryEntryName(directoryContext.get(), nullptr); // get the next entry
        filepath_join(pathName, directory, entry);
    } while (!FS_IsStringEmpty(entry));

    if (func_pos(0) > 1) {
        // Move to a new line if necessary
        strz->len = 0;
        qbs_print(strz, 1);
    }

    // Print the free volume space
    qbs_set(strz, qbs_add(qbs_str(FS_GetFreeDiskSpace(directory.c_str())), qbs_new_txt_len(" Bytes free", 11)));
    qbs_print(strz, 1);
}

/// @brief Deletes files from disk.
/// @param str The file(s) to delete (may contain wildcard at the final level).
void sub_kill(qbs *str) {
    if (is_error_pending()) {
        return;
    }

    std::string directory, pathName, fileSpec(reinterpret_cast<char *>(str->chr), str->len);
    filepath_split(filepath_fix_directory(fileSpec), directory, pathName); // split the file path

    auto directoryContext = std::make_unique<DirectoryContext>();
    auto entry = FS_GetDirectoryEntryName(directoryContext.get(), fileSpec.c_str()); // get the first entry

    // Keep looking through the entries until we file a file
    while (!FS_IsStringEmpty(entry)) {
        filepath_join(pathName, directory, entry);

        if (FS_FileExists(pathName.c_str()))
            break;

        entry = FS_GetDirectoryEntryName(directoryContext.get(), nullptr); // get the next entry
    }

    // Check if we have exhausted the entries without ever finding a file
    if (FS_IsStringEmpty(entry)) {
        // This behavior is per QBasic 1.1
        error(QB_ERROR_FILE_NOT_FOUND);
        return;
    }

    // Process all matches
    do {
        // We'll delete only if it is a file
        if (FS_FileExists(pathName.c_str())) {
            if (remove(pathName.c_str())) {
                switch (errno) {
                case ENOENT:
                    error(QB_ERROR_FILE_NOT_FOUND);
                    break;

                case EACCES:
                    error(QB_ERROR_PATH_FILE_ACCESS_ERROR);
                    break;

                default:
                    error(QB_ERROR_BAD_FILE_NAME);
                }
            }
        }

        entry = FS_GetDirectoryEntryName(directoryContext.get(), nullptr); // get the next entry
        filepath_join(pathName, directory, entry);
    } while (!FS_IsStringEmpty(entry));
}

/// @brief Creates a new directory.
/// @param str The directory path name to create.
void sub_mkdir(qbs *str) {
    if (is_error_pending()) {
        return;
    }

    std::string pathName(reinterpret_cast<char *>(str->chr), str->len);

#ifdef QB64_WINDOWS
    if (mkdir(filepath_fix_directory(pathName)) == -1)
#else
    if (mkdir(filepath_fix_directory(pathName), S_IRWXU | S_IRWXG) == -1)
#endif
    {
        if (errno == EEXIST) {
            error(QB_ERROR_PATH_FILE_ACCESS_ERROR);
            return;
        } // path / file access error

        error(QB_ERROR_PATH_NOT_FOUND); // assume errno == ENOENT; path not found
    }
}

/// @brief Renames a file or directory.
/// @param oldname The old file / directory name.
/// @param newname The new file / directory name.
void sub_name(qbs *oldname, qbs *newname) {
    if (is_error_pending()) {
        return;
    }

    std::string pathNameOld(reinterpret_cast<char *>(oldname->chr), oldname->len), pathNameNew(reinterpret_cast<char *>(newname->chr), newname->len);

    if (rename(filepath_fix_directory(pathNameOld), filepath_fix_directory(pathNameNew))) {
        auto i = errno;

        if (i == ENOENT) {
            error(QB_ERROR_FILE_NOT_FOUND);
            return;
        } // file not found

        if (i == EINVAL) {
            error(QB_ERROR_BAD_FILE_NAME);
            return;
        } // bad file name

        if (i == EACCES) {
            error(QB_ERROR_PATH_FILE_ACCESS_ERROR);
            return;
        } // path / file access error

        error(QB_ERROR_ILLEGAL_FUNCTION_CALL); // illegal function call (assumed)
    }
}

/// @brief Deletes an empty directory.
/// @param str The path name of the directory to delete.
void sub_rmdir(qbs *str) {
    if (is_error_pending()) {
        return;
    }

    std::string pathName(reinterpret_cast<char *>(str->chr), str->len);

    if (rmdir(filepath_fix_directory(pathName)) == -1) {
        if (errno == ENOTEMPTY) {
            error(QB_ERROR_PATH_FILE_ACCESS_ERROR);
            return;
        } // path/file access error; not an empty directory

        error(QB_ERROR_PATH_NOT_FOUND); // assume errno == ENOENT; path not found
    }
}
