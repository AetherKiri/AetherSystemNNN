#pragma once
#include "emberfall/sdl_presentation.hpp"

namespace emberfall::sdl {
enum class SystemAction {
    Save,
    Load,
    Settings,
    Hide,
    Skip,
    Backlog,
    Auto,
    Resume,
    Title,
    ConfirmTitle,
    CancelTitle
};

class PanelBackground {
public:
    PanelBackground(GameSession &game, const Config &config, nnn::RuntimeMode mode, int page = 1);
    const Surface &Frame(uint32_t ms, const scene::InputState &input);
    void SetPage(int page);

private:
    const Config &config_;
    nnn::RuntimeMode mode_;
    std::unique_ptr<GameSession> script_;
    Surface base_;
    bool loop_ = false;
    int page_ = 0;
};

class SystemMenu {
public:
    static std::unique_ptr<SystemMenu> Open(GameSession &game, bool can_save);
    const Surface &Frame(Presentation &presentation, uint32_t ms, const scene::InputState &input);
    const std::vector<Button> &buttons() const { return confirming_ ? dialog_buttons_ : buttons_; }
    bool AskTitle();
    bool confirming() const { return confirming_; }

private:
    SystemMenu(GameSession &game, Config config, bool can_save);
    Config cfg_;
    PanelBackground background_;
    bool confirming_ = false, print_menu_ = true;
    std::shared_ptr<const render::Texture> base_, dialog_;
    Surface output_;
    std::vector<Button> buttons_, dialog_buttons_;
    int base_x_ = 0, base_y_ = 0, dialog_x_ = 0, dialog_y_ = 0;
};

class GameNotice {
public:
    explicit GameNotice(const std::filesystem::path &root);
    void Quick(GameSession &game, bool saving);
    void Show(GameSession &game, unsigned number);
    bool Tick(GameSession &game, uint32_t ms);
    void Paint(Surface &surface) const;
    void Clear() {
        number_ = 0;
        image_.reset();
    }
    unsigned number() const { return number_; }

private:
    struct Phase {
        int x = 0, y = 0, alpha = 100, time = 30, sound = 0;
    };
    Config setup_, game_;
    std::array<Phase, 3> phases_{};
    std::shared_ptr<const render::Texture> image_;
    Rect source_{};
    unsigned number_ = 0, period_ = 1;
    uint64_t elapsed_ = 0;
    int phase_ = 0;
};

// Reads the shared PC button atlas, including disabled, pressed and hover frames.
Button ReadPanelButton(GameSession &game, const Config &cfg, const std::string &key, Button defaults, bool first,
                       bool standalone);
} // namespace emberfall::sdl
