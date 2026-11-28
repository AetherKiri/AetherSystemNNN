#include "emberfall/sdl_startup.hpp"
#include <algorithm>
#include <sstream>

namespace emberfall::sdl {
namespace {
std::string Field(const Config &cfg, const std::string &key, std::string_view fallback = {}) {
    return std::string(cfg.field(key).value_or(fallback));
}
} // namespace
Config Startup::Load(const std::string &name) const {
    return Config::menu(nnn::game_config::read(game_.runtime()->root(), "init", name + ".xtx"));
}
Startup::Startup(GameSession &game) : game_(game) {
    const auto cfg = game.shared_config_snapshot();
    frame_.width = cfg.screen_width;
    frame_.height = cfg.screen_height;
    Follow(Field(Load("nothing"), "nextMode", "logo"));
}
const char *Startup::name() const {
    switch (stage_) {
    case Stage::Logo:
        return "logo";
    case Stage::Opening:
        return "opening";
    case Stage::Movie:
        return "opening-movie";
    default:
        return "title";
    }
}
int Startup::SlideOption(const char *field, int fallback, bool custom) const {
    const auto value = config_.integer(std::string("default") + field, fallback);
    return custom ? config_.integer(std::string(field) + std::to_string(slide_), value) : value;
}
bool Startup::LoadSlide() {
    const int count = std::clamp(config_.integer("logoNumber", 1), 0, 8);
    while (++slide_ <= count) {
        image_ = SystemTexture(game_, Field(config_, "filename" + std::to_string(slide_)));
        if (image_) {
            time_ = 0;
            return true;
        }
    }
    return false;
}
void Startup::Follow(std::string next) {
    for (;;) {
        next = nnn::game_config::ascii_lower(std::move(next));
        if (next == "logo" || next == "2")
            stage_ = Stage::Logo;
        else if (next == "opening" || next == "3")
            stage_ = Stage::Opening;
        else if (next == "printmovie" || next == "26")
            stage_ = Stage::Movie;
        else {
            stage_ = Stage::Title;
            return;
        }
        if (!visited_.insert(stage_).second) {
            stage_ = Stage::Title;
            return;
        }
        config_ = Load(stage_ == Stage::Movie ? "printMovie" : name());
        script_.clear();
        image_.reset();
        movie_.clear();
        time_ = 0;
        if (stage_ == Stage::Logo) {
            slide_ = 0;
            if (LoadSlide())
                return;
        } else if (stage_ == Stage::Opening) {
            script_ = config_.integer("backScriptFlag", 0) ? Field(config_, "backScriptName") : "";
            if (script_.empty())
                image_ = SystemTexture(game_, Field(config_, "filenameBG"));
            if (!script_.empty() || image_) {
                loop_ = config_.integer("backScriptLoopFlag", 0) != 0;
                game_.start_ui_background(script_, int(nnn::RuntimeMode::Opening), true);
                if (!script_.empty())
                    game_.step_ui_background({}, loop_);
                const int bgm = config_.integer("bgmNumber", -1);
                if (bgm >= 0)
                    game_.audio().play_menu_music(
                        bgm, config_.integer("bgmLoop", 0), config_.integer("bgmVolume", 0),
                        config_.integer("bgmFadeInTime", -1), config_.integer("bgmRestartFlag", 1) != 0);
                return;
            }
        } else {
            const int select = config_.integer("selectByVarFlag", 0);
            const auto variable =
                Field(config_, "selectMovieVarName", "\x83\x80\x81\x5b\x83\x72\x81\x5b\x94\xd4\x8d\x86");
            const auto number = select ? game_.named_variable(variable, false, -1) : 0;
            if (select != -1 || number != 0) {
                auto filename = Field(config_, "movieFileName", "default.wmv");
                if (number > 0) {
                    std::istringstream rows(
                        nnn::game_config::read(game_.runtime()->root(), "spt", "movielist.xtx"));
                    std::string line;
                    for (int i = 1; i <= number && std::getline(rows, line); ++i)
                        if (i == number) {
                            size_t at = 0;
                            auto token = nnn::game_config::name_token(line, at);
                            if (token)
                                filename = std::string(*token);
                        }
                }
                movie_ = nnn::resource::find_file(nnn::resource::find_directory(game_.runtime()->root(), "movie"),
                                                  filename, GameText::Filename);
                if (!movie_.empty())
                    return;
            }
        }
        next = Field(config_, "nextMode", "title");
    }
}
void Startup::Next() { Follow(Field(config_, "nextMode", "title")); }
void Startup::MovieFinished() {
    if (stage_ == Stage::Movie)
        Next();
}
void Startup::Skip() {
    if (stage_ == Stage::Logo) {
        if (config_.integer("useCustomSkipFlag", 0) && !config_.integer("skipOK" + std::to_string(slide_), 1))
            return;
        if (LoadSlide())
            return;
    } else if (stage_ != Stage::Opening)
        return;
    Next();
}
void Startup::PaintImage() {
    frame_.rgb.assign(size_t(frame_.width) * frame_.height * 3, 0);
    if (image_)
        render::paint_texture(frame_, *image_, {0, 0, image_->canvas_width, image_->canvas_height}, {0, 0});
}
const Surface *Startup::Tick(uint32_t ms, const scene::InputState &input) {
    if (stage_ == Stage::Logo) {
        const bool custom = config_.integer("useCustomTimeFlag", 0) != 0;
        const unsigned period = std::max(1U, game_.frame_ms());
        auto duration = [&](const char *key, int fallback) {
            return uint64_t(std::clamp(SlideOption(key, fallback, custom), 0, 10000)) * period;
        };
        const auto fade_in = duration("FadeInTime", 20), keep = duration("KeepTime", 20),
                   fade_out = duration("FadeOutTime", 10);
        const auto before = time_;
        time_ += ms;
        if (time_ >= fade_in + keep + fade_out) {
            if (!LoadSlide())
                Next();
            return stage_ == Stage::Logo ? Tick(0, input) : nullptr;
        }
        if (!frame_.rgb.empty() && before >= fade_in && time_ < fade_in + keep && before > 0)
            return nullptr;
        PaintImage();
        const bool entering = time_ < fade_in;
        const auto alpha = entering                 ? (fade_in - time_) * 100 / fade_in
                           : time_ > fade_in + keep ? (time_ - fade_in - keep) * 100 / fade_out
                                                    : 0;
        if (alpha) {
            std::array<int, 3> color;
            for (int i = 0; i < 3; ++i) {
                auto key = std::string(entering ? "FadeInColor" : "FadeOutColor") + "RGB"[i];
                color[i] = std::clamp(SlideOption(key.c_str(), 255, config_.integer("useCustomColorFlag", 0) != 0),
                                      0, 255);
            }
            render::paint_rectangle(frame_, {0, 0, int(frame_.width), int(frame_.height)}, color, int(alpha));
        }
        return &frame_;
    }
    if (stage_ == Stage::Opening) {
        if (!script_.empty()) {
            const auto &state = game_.tick_ui_background(input, loop_, ms);
            if (state.wait == scene::Wait::Ended || state.wait == scene::Wait::Error) {
                Next();
                return nullptr;
            }
            const auto &result = game_.surface();
            game_.after_present();
            return &result;
        }
        if (!time_) {
            PaintImage();
            time_ = 1;
            return &frame_;
        }
    }
    return nullptr;
}
} // namespace emberfall::sdl
