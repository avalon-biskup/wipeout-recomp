// The user's own copy of the game. The rules and texts are those of launcher/GameData.swift: a change there belongs here too.
#pragma once
#include <functional>
#include <stdexcept>
#include <string>

struct ImportError : std::runtime_error { using std::runtime_error::runtime_error; };
namespace gamedata {
/// Told how much is done, from 0 to 1; false stops the import.
using Progress = std::function<bool(double)>;
bool isReady(const std::string &support);
/// What an import that was cut short left behind.
void clean(const std::string &support);
/// Finds the CD image in what was chosen (the image, an eXoDOS zip, a folder with the game installed) and copies it to `support` as the engine
/// wants it: extracted/ and CD/. Nothing that works is replaced before the new copy is complete. Throws ImportError.
void add(const std::string &chosen, const std::string &support, const Progress &progress);
std::string leaf(const std::string &path);
std::string extension(const std::string &path);     // in lower case, without the dot
bool isDirectory(const std::string &path);
}
