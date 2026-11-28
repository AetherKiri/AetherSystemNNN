#pragma once

#include "emberfall/sdl_presentation.hpp"
#include <set>

namespace emberfall::sdl {

// The cold launch follows nothing.nextMode. Returning from a story enters the title directly.
class Startup {
public:
    enum class Stage { Logo, Opening, Movie, Title };
    explicit Startup(GameSession &game);
    Stage stage() const { return stage_; }
    const char *name() const;
    const Surface *Tick(uint32_t elapsed, const scene::InputState &input);
    void Skip();
    void MovieFinished();
    const std::filesystem::path &movie() const { return movie_; }
    bool movie_skippable() const { return !config_.integer("noSkipFlag", 0); }

private:
    GameSession &game_;
    Stage stage_ = Stage::Title;
    Config config_{""};
    std::set<Stage> visited_;
    int slide_ = 0;
    uint64_t time_ = 0;
    Surface frame_;
    std::shared_ptr<const render::Texture> image_;
    std::string script_;
    std::filesystem::path movie_;
    bool loop_ = false;
    Config Load(const std::string &name) const;
    void Follow(std::string next);
    void Next();
    bool LoadSlide();
    int SlideOption(const char *field, int fallback, bool custom) const;
    void PaintImage();
};
} // namespace emberfall::sdl
