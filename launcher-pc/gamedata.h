// The user's own copies of the games. The rules and texts are those of launcher/GameData.swift: a change there belongs here too.
#pragma once
#include <functional>
#include <stdexcept>
#include <string>

struct ImportError : std::runtime_error { using std::runtime_error::runtime_error; };
/// Not the copy's fault: a full disk, a folder that can't be written.
struct DiskError : ImportError { using ImportError::ImportError; };
namespace gamedata {
/// Told how much is done, from 0 to 1; false stops the import.
using Progress = std::function<bool(double)>;
enum Title { First, W2097, XL, Titles };        // 2097 and XL are one game under two names, and one entry in the launcher: the copy the user has says which program runs
inline const char *const titles[Titles] = {"Wipeout", "Wipeout 2097", "Wipeout XL"}, *const keys[Titles] = {"wipeout", "2097", "xl"}, *const both = "Wipeout 2097 / Wipeout XL";
/// Where its copy and its saves are.
std::string home(Title t, const std::string &support);
bool isReady(Title t, const std::string &support);
/// Wipeout 2097 and XL also run without: an .iso or an installed game has none.
bool hasMusic(Title t, const std::string &support);
/// What an import that was cut short left behind.
void clean(const std::string &support);
/// Finds the CD image in what was chosen (the image, a zip, a folder with the game installed), sees which game it is, and copies it to `support` as
/// its engine wants it: extracted/ and CD/, or 2097/game or xl/game. Nothing that works is replaced before the new copy is complete. Throws ImportError.
/// `only`: refuses the other entry's games (First, or 2097 and XL); Titles takes any.
Title add(const std::string &chosen, const std::string &support, const Progress &progress, Title only = Titles);
std::string leaf(const std::string &path);
std::string extension(const std::string &path);     // in lower case, without the dot
bool isDirectory(const std::string &path);
}
