// Runs the real game on the track being edited. The engine and its files come with the editor; its saves are kept apart from the game's.
#pragma once
#include "editor.h"
#include <SDL3/SDL.h>
extern std::string resources;       // the folder with extracted/, gen/, CD/, examples/ and ui.ttf, ends in a separator
struct TestDrive {
    std::string error; bool running() const { return process; }
    void start(const Built &, int pilot, bool rivals, bool wide), stop(), poll();   // poll: every frame
private:
    SDL_Process *process = nullptr; bool stopped = false; std::string log;
};
