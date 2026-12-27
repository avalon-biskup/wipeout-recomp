// Which controller button does what in a race: the rules of launcher/Buttons.swift.
#pragma once
#include <algorithm>
#include <set>
#include <string>
#include <vector>

enum Action { Thrust, Fire, Drop, LeftBrake, RightBrake, View, Pause, Actions };
inline const char *const actionKeys[Actions] = {"thrust", "fire", "drop", "left", "right", "view", "pause"}, *const actionNames[Actions] = {"Thrust", "Fire weapon", "Drop weapon", "Left airbrake", "Right airbrake", "Change view", "Pause"};
/// SDL's names, which say where a button is, and what is printed on it: on Xbox and other controllers, PlayStation's, Nintendo's. The D-pad steers and is not here.
struct Button { const char *key, *names[3]; };
inline const Button buttonNames[] = {
    {"a", {"A", "Cross", "B"}}, {"b", {"B", "Circle", "A"}}, {"x", {"X", "Square", "Y"}}, {"y", {"Y", "Triangle", "X"}}, {"leftshoulder", {"LB", "L1", "L"}}, {"rightshoulder", {"RB", "R1", "R"}}, {"lefttrigger", {"LT", "L2", "ZL"}}, {"righttrigger", {"RT", "R2", "ZR"}},
    {"leftstick", {"Left stick click", "L3", "Left stick click"}}, {"rightstick", {"Right stick click", "R3", "Right stick click"}}, {"back", {"Back", "Share", "Minus"}}, {"start", {"Start", "Options", "Plus"}}, {"misc1", {"Share", "Mute", "Capture"}}, {"touchpad", {"Touchpad", "Touchpad", "Touchpad"}},
    {"paddle1", {"Paddle 1", "Paddle 1", "Paddle 1"}}, {"paddle2", {"Paddle 2", "Paddle 2", "Paddle 2"}}, {"paddle3", {"Paddle 3", "Paddle 3", "Paddle 3"}}, {"paddle4", {"Paddle 4", "Paddle 4", "Paddle 4"}}};
inline const Button *findButton(const std::string &key) { for (auto &b : buttonNames) if (key == b.key) return &b; return nullptr; }
inline std::vector<std::string> split(const std::string &s, char at) { std::vector<std::string> v(1); for (char c : s) if (c == at) v.emplace_back(); else v.back() += c; return v; }

struct ButtonMap {
    bool later; std::vector<std::string> buttons[Actions];      // later: 2097 and XL, which can also drop a weapon
    explicit ButtonMap(bool later_) : later(later_) { reset(); }
    bool operator==(const ButtonMap &o) const { return later == o.later && std::equal(buttons, buttons + Actions, o.buttons); }
    void reset() { buttons[Thrust] = {"a"}; buttons[Fire] = {"x"}; if (later) buttons[Drop] = {"b"}; else buttons[Fire].push_back("b"); buttons[LeftBrake] = {"leftshoulder", "lefttrigger"}; buttons[RightBrake] = {"rightshoulder", "righttrigger"}; buttons[View] = {"y"}; buttons[Pause] = {"start"}; }
    bool standard() const { return *this == ButtonMap(later); }
    std::vector<int> actions() const { std::vector<int> v; for (int a = 0; a < Actions; a++) if (later || a != Drop) v.push_back(a); return v; }
    /// The action gets this button alone. One that loses its only button gets the action's old ones.
    void assign(const std::string &b, int action) { auto old = buttons[action]; buttons[action] = {b}; for (int a : actions()) if (a != action && std::erase(buttons[a], b) && buttons[a].empty()) buttons[a] = old; }
    /// As the engines read it (--buttons), and as it is saved.
    std::string text() const { std::string t; for (int a : actions()) { t += (t.empty() ? "" : ",") + std::string(actionKeys[a]) + "="; for (size_t i = 0; i < buttons[a].size(); i++) t += (i ? "+" : "") + buttons[a][i]; } return t; }
    /// Anything but a whole map changes nothing.
    void read(const std::string &text) {
        ButtonMap n(later); std::set<int> found; std::set<std::string> seen; auto all = actions();
        for (auto &part : split(text, ',')) { size_t e = part.find('='); if (e == std::string::npos) return; int a = 0; while (a < Actions && part.substr(0, e) != actionKeys[a]) a++; if (std::find(all.begin(), all.end(), a) == all.end() || !found.insert(a).second) return;
            n.buttons[a] = split(part.substr(e + 1), '+'); for (auto &b : n.buttons[a]) if (!findButton(b) || !seen.insert(b).second) return; }
        if (found.size() == all.size()) *this = n; }
    std::string label(int action, int model) const { int maker = model >> 16 & 0xffff, i = maker == 0x054c ? 1 : maker == 0x057e ? 2 : 0; std::string t; for (auto &b : buttons[action]) t += (t.empty() ? "" : " or ") + std::string(findButton(b)->names[i]); return t; }
};
