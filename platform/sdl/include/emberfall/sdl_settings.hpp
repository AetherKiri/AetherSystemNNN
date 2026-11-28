#pragma once

#include "emberfall/sdl_presentation.hpp"

namespace emberfall::sdl {

// A settings visit owns its decorative script. The suspended story/title keeps
// its VM and mixer. Both sessions use the game's existing RuntimeContext.
class SettingsPage {
public:
    enum class Action { None, Close, Windowed, Fullscreen };
    enum class Pointer { Move, Down, Up, Cancel };
    enum class Key { Previous, Next, Left, Right, Confirm };

    static std::unique_ptr<SettingsPage> Open(GameSession &game, Presentation &presentation, int remembered_page);
    ~SettingsPage();
    SettingsPage(const SettingsPage &) = delete;
    SettingsPage &operator=(const SettingsPage &) = delete;

    const Surface *Frame(uint32_t elapsed_ms);
    Action Point(Pointer event, int x, int y);
    Action Press(Key key);
    int page() const;

private:
    struct Impl;
    explicit SettingsPage(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};
} // namespace emberfall::sdl
