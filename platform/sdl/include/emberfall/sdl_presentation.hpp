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
};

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
    std::vector<Button> TitleButtons(GameSession &game, bool has_saves);
    std::vector<Button> Rows(const std::vector<std::string> &labels, unsigned width, unsigned height) const;
    void PaintButtons(Surface &surface, const std::vector<Button> &buttons, int selection);
    void Label(Surface &surface, const std::string &value, int x, int y, int size, SDL_Color color);
    const Config &WindowConfig() const { return window_; }
    std::shared_ptr<const render::Texture> WindowTexture(GameSession &game, bool name, int script = 0, int font = 0) const;
    const GameText text;

private:
    const Config title_, window_, print_;
    std::shared_ptr<const emberfall::render::Texture> title_image_;
    Surface title_surface_;
    std::string title_script_;
    bool title_loop_ = false;
    TTF_Font *font_ = nullptr;
    emberfall::scene::StoryCompositor compositor_;
    std::optional<emberfall::scene::PlaneKey> plane_key_;
    void Text(SDL_Surface *target, const std::string &value, int x, int y, int size, int wrap, SDL_Color color = {255,255,255,255});
    void UpdatePlane(GameSession &game, const emberfall::scene::PlaneKey &key, uint32_t elapsed);
    std::string body_;
    std::vector<size_t> glyph_ends_;
    uint64_t sequence_ = UINT64_MAX;
    unsigned visible_ = 0;
public:
    const Surface &TitleSurface(GameSession &game);
};

} // namespace emberfall::sdl
