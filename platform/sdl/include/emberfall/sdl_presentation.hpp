#pragma once

#include "emberfall/sdl_text.hpp"
#include "emberfall/story_compositor.hpp"
#include "nnn/game_name_list.hpp"
#include <SDL_ttf.h>

namespace emberfall::sdl {

using emberfall::scene::GameSession;
using Surface = emberfall::render::Surface;
using Rect = emberfall::render::Rect;
using Config = nnn::game_config::NameListSetup;

std::shared_ptr<const render::Texture> SystemTexture(GameSession &game, std::string name);

struct Button {
    Rect bounds{};
    std::string text;
    int value = 0;
    bool enabled = true;
    std::shared_ptr<const emberfall::render::Texture> art;
    emberfall::render::Point normal{}, selected{};
    emberfall::render::Point pressed{}, disabled{-1, -1};
    std::array<int, 4> patterns{1, 1, 1, 1}, speeds{1, 1, 1, 1}, types{1, 1, 1, 1};
    bool horizontal = false;
    int sound = 0, voice = 0, click_frames = 0;
    Rect hit{}, mask{};
    bool pixel_hit = false, hit_only = false;
    bool Contains(int x, int y) const;
};

enum class StoryControl { Menu, QuickSave, QuickLoad, Settings, Backlog, Save, Load, Auto, Skip, Hide, FilmSkip };
enum class TitleAction { Start, Load, Settings, Extras, Exit, LastLoad = 100, Website };

class Presentation {
public:
    Presentation(const std::filesystem::path &root, const std::string &font);
    ~Presentation();
    Presentation(const Presentation &) = delete;
    Presentation &operator=(const Presentation &) = delete;

    void StartTitle(GameSession &game);
    void UpdateTitle(GameSession &game, const emberfall::scene::InputState &input, uint32_t ms);
    void ResetStory();
    void Story(GameSession &game, uint32_t elapsed, bool force, const std::function<void(const Surface &)> &submit);
    std::vector<Button> TitleButtons(GameSession &game, bool has_saves, bool has_last);
    std::string Website() const;
    const std::vector<Button> &StoryButtons(GameSession &game);
    void AdvanceButtons(uint32_t elapsed, unsigned period, int focus, int pressed);
    bool AnimatedButtons(const std::vector<Button> &buttons, int focus, int pressed) const;
    std::vector<Button> Rows(const std::vector<std::string> &labels, unsigned width, unsigned height) const;
    void PaintButtons(Surface &surface, const std::vector<Button> &buttons, int selection, int pressed = -1,
                      bool title = false);
    bool TitleReady() const { return title_frame_ >= title_fade_ + title_wait_ + title_reveal_; }
    void SkipTitleEntrance();
    void Label(Surface &surface, const std::string &value, int x, int y, int size, SDL_Color color, int width = 0);
    size_t FittingText(const std::string &line, int size, int width, int spacing);
    const Config &WindowConfig() const { return window_; }
    std::shared_ptr<const render::Texture> WindowTexture(GameSession &game, bool name, int script = 0, int font = 0) const;
    const GameText text;

private:
    const Config title_, window_, print_, game_config_, cursor_;
    std::map<std::string, SDL_Color> speaker_colors_;
    bool controls_loaded_ = false;
    std::vector<Button> story_buttons_, visible_buttons_;
    uint64_t button_ms_ = 0, cursor_ms_ = 0;
    unsigned period_ = 20;
    int last_focus_ = -1, last_pressed_ = -1;
    std::shared_ptr<const emberfall::render::Texture> title_image_;
    Surface title_surface_;
    std::string title_script_;
    bool title_loop_ = false;
    uint64_t title_elapsed_ = 0;
    int title_frame_ = 0, title_fade_ = 0, title_wait_ = 0, title_reveal_ = 0, title_effect_ = 0;
    TTF_Font *font_ = nullptr;
    emberfall::scene::StoryCompositor compositor_;
    std::optional<emberfall::scene::PlaneKey> plane_key_;
    void Text(SDL_Surface *target, const std::string &value, int x, int y, int size, int wrap, SDL_Color color = {255,255,255,255});
    void UpdatePlane(GameSession &game, const emberfall::scene::PlaneKey &key, uint32_t elapsed);
    struct Annotation {
        size_t first, end;
        std::string label;
        bool emphasis;
    };
    void ParseDialogueMarkup(std::string &message, bool single_byte, std::vector<Annotation> &annotations) const;
    render::Point DrawDialogueText(SDL_Surface *target, const std::string &line, size_t visible, int x, int y,
                                   int right, int size, int dx, int dy, int spacing, SDL_Color ink,
                                   SDL_Color shade, const std::vector<Annotation> &annotations);
    std::string body_, speaker_;
    std::vector<Annotation> annotations_;
    bool name_window_ = false;
    int64_t cursor_phase_ = -1;
    std::vector<size_t> glyph_ends_;
    uint64_t sequence_ = UINT64_MAX;
    unsigned visible_ = 0;
public:
    const Surface &TitleSurface(GameSession &game);
};

} // namespace emberfall::sdl
