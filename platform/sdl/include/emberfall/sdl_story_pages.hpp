#pragma once
#include "emberfall/sdl_system_menu.hpp"

namespace emberfall::sdl {

class SlotsPage {
public:
    using ReadSlot = std::function<std::optional<nnn::snapshot::Bytes>(int)>;
    enum Command { Back = -1, Up = -2, Down = -3, Accept = -4, Cancel = -5, FirstTab = -10 };
    SlotsPage(GameSession &game, bool saving, int quick, int last, ReadSlot read);
    const Surface &Frame(Presentation &present, uint32_t ms, const scene::InputState &input, int focus);
    const std::vector<Button> &buttons() const { return overwrite_ >= 0 ? dialog_buttons_ : buttons_; }
    int page() const { return page_ + 1; }
    int overwrite() const { return overwrite_; }
    bool Select(int value, int &slot);
    bool BackOverlay();
    void Refresh();

private:
    struct Card {
        Rect rect;
        bool exists = false, corrupt = false;
        GameSession::PcSavePreview preview;
        std::shared_ptr<render::Texture> thumbnail;
    };
    GameSession &game_;
    Config cfg_, data_;
    const bool saving_;
    int quick_, last_, columns_, rows_, pages_, mode_, page_, overwrite_ = -1;
    ReadSlot read_;
    PanelBackground backdrop_;
    std::map<std::string, std::shared_ptr<const render::Texture>> art_;
    std::vector<Card> cards_;
    std::vector<Button> buttons_, dialog_buttons_;
    Surface output_;
    std::shared_ptr<const render::Texture> Art(const std::string &name);
    void Digits(const std::string &name, const std::string &digits, int x, int y, int w, int h, int advance);
    void CardArt(Presentation &present, const Card &card, int slot, bool selected);
};

class BacklogPage {
public:
    enum Command { Back = -1, Up = -2, Down = -3 };
    BacklogPage(GameSession &game, Presentation &presentation);
    const Surface &Frame(Presentation &present, uint32_t ms, const scene::InputState &input);
    const std::vector<Button> &buttons() const { return buttons_; }
    bool Select(int command);
    void Scroll(int lines);
    int first() const { return first_; }
    int rows() const { return int(lines_.size()); }

private:
    struct Line {
        std::string text;
        std::vector<std::string> voices;
        uint64_t jump = 0;
        SDL_Color color{255, 255, 255, 255};
        size_t next = 0;
    };
    GameSession &game_;
    Config cfg_;
    PanelBackground backdrop_;
    Surface output_;
    std::vector<Line> lines_;
    std::vector<Button> buttons_;
    int first_ = 0, visible_, x_, y_, step_, font_;
    void Layout();
};
} // namespace emberfall::sdl
