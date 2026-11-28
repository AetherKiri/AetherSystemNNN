#include "emberfall/sdl_story_pages.hpp"
#include <algorithm>
#include <iomanip>
#include <sstream>

namespace emberfall::sdl {
namespace {
Config Load(GameSession &game, const char *file) {
    return Config::menu(nnn::game_config::read(game.runtime()->root(), "init", file));
}
std::string Field(const Config &cfg, const std::string &key, std::string_view fallback = {}) {
    return std::string(cfg.field(key).value_or(fallback));
}
std::string Dig(int n, int count) {
    auto s = std::to_string(n);
    return std::string(std::max(0, count - int(s.size())), '0') + s;
}
void Paint(Surface &out, const std::shared_ptr<const render::Texture> &tex, int x, int y) {
    if (tex)
        render::paint_texture(out, *tex, {0, 0, tex->canvas_width, tex->canvas_height}, {x, y});
}
Button Nav(GameSession &game, const Config &cfg, const std::string &key, int value, Rect r,
           const std::string &fallback) {
    Button b;
    b.bounds = r;
    b.value = value;
    b = ReadPanelButton(game, cfg, key, std::move(b), true, true);
    if (!b.art)
        b.art = SystemTexture(game, fallback);
    b.text = key;
    return b;
}
SDL_Color Ink(const Config &cfg, const std::string &key, SDL_Color def = {255, 255, 255, 255}) {
    return {Uint8(std::clamp(cfg.integer(key + "R", def.r), 0, 255)),
            Uint8(std::clamp(cfg.integer(key + "G", def.g), 0, 255)),
            Uint8(std::clamp(cfg.integer(key + "B", def.b), 0, 255)), 255};
}
} // namespace
SlotsPage::SlotsPage(GameSession &g, bool saving, int quick, int last, ReadSlot read)
    : game_(g), cfg_(Load(g, saving ? "save.xtx" : "load.xtx")), data_(Load(g, "dataFile.xtx")), saving_(saving),
      quick_(quick), last_(last), columns_(std::clamp(cfg_.integer("blockNumberX", 4), 1, 16)),
      rows_(std::clamp(cfg_.integer("blockNumberY", 3), 1, 16)),
      pages_(std::clamp(cfg_.integer("page", 10), 1, 1000 / (columns_ * rows_))),
      mode_(std::clamp(cfg_.integer("pageMode", pages_ > 1), 0, 2)),
      page_(mode_ ? std::clamp(last / (columns_ * rows_), 0, pages_ - 1) : 0), read_(std::move(read)),
      backdrop_(g, cfg_, saving ? nnn::RuntimeMode::Save : nnn::RuntimeMode::Load, page_ + 1) {
    const int x = cfg_.integer("dialogX", 331), y = cfg_.integer("dialogY", 277);
    for (bool ok : {true, false}) {
        auto b = Nav(g, cfg_, ok ? "dialogOk" : "dialogCancel", ok ? Accept : Cancel, {ok ? 90 : 323, 60, 192, 72},
                     ok ? "ta_dialog_bt01" : "ta_dialog_bt02");
        b.bounds.x += x;
        b.hit.x += x;
        b.bounds.y += y;
        b.hit.y += y;
        dialog_buttons_.push_back(std::move(b));
    }
    Refresh();
}
std::shared_ptr<const render::Texture> SlotsPage::Art(const std::string &name) {
    auto [it, inserted] = art_.try_emplace(name);
    if (inserted)
        it->second = SystemTexture(game_, name);
    return it->second;
}
void SlotsPage::Refresh() {
    cards_.clear();
    buttons_.clear();
    overwrite_ = -1;
    const int count = columns_ * rows_;
    const int cw = std::clamp(data_.integer("areaSizeX", 132), 1, 4096),
              ch = std::clamp(data_.integer("areaSizeY", 100), 1, 4096);
    for (int i = 0; i < count; ++i) {
        const int slot = page_ * count + i;
        Card c;
        c.rect = {cfg_.integer("printX", 85) + i % columns_ * cfg_.integer("nextX", 166),
                  cfg_.integer("printY", 113) + i / columns_ * cfg_.integer("nextY", 124), cw, ch};
        try {
            if (auto bytes = read_(slot)) {
                c.exists = true;
                c.preview = GameSession::inspect_pc_save(*bytes, 512 * 512);
                auto &v = c.preview;
                if (v.width > 0 && v.height > 0 && v.pixels.size() == size_t(v.width) * v.height) {
                    const auto info = game_.shared_config_snapshot();
                    const int w = std::clamp(data_.integer("picSizeX", cw), 1, info.screen_width),
                              h = std::clamp(data_.integer("picSizeY", ch), 1, info.screen_height);
                    auto image = std::make_shared<render::Texture>();
                    image->canvas_width = w;
                    image->canvas_height = h;
                    image->content = {0, 0, w, h};
                    image->pixels.width = w;
                    image->pixels.height = h;
                    image->pixels.rgba.resize(size_t(w) * h * 4);
                    for (int y = 0; y < h; ++y)
                        for (int x = 0; x < w; ++x) {
                            auto pixel = v.pixels[size_t(y * v.height / h) * v.width + x * v.width / w];
                            auto off = (size_t(y) * w + x) * 4;
                            image->pixels.rgba[off] = uint8_t(pixel >> 16);
                            image->pixels.rgba[off + 1] = uint8_t(pixel >> 8);
                            image->pixels.rgba[off + 2] = uint8_t(pixel);
                            image->pixels.rgba[off + 3] = 255;
                        }
                    c.thumbnail = std::move(image);
                }
            }
        } catch (const std::exception &) {
            c.exists = true;
            c.corrupt = true;
        }
        Button b;
        b.bounds = c.rect;
        b.value = slot;
        b.hit_only = true;
        b.enabled = (slot != quick_ || cfg_.integer(saving_ ? "quickSaveSelectOk" : "quickLoadSelectOk", 0)) &&
                    (saving_ || (c.exists && !c.corrupt));
        buttons_.push_back(b);
        cards_.push_back(std::move(c));
    }
    if (mode_ == 1) {
        if (page_ > 0)
            buttons_.push_back(Nav(game_, cfg_, "Up", Up, {616, 16, 48, 48}, "ta_up_bt01"));
        if (page_ + 1 < pages_)
            buttons_.push_back(Nav(game_, cfg_, "Down", Down, {616, 646, 48, 48}, "ta_down_bt01"));
    } else if (mode_ == 2) {
        Button last;
        last.bounds = {0, 0, 16, 16};
        for (int i = 0; i < pages_; ++i) {
            const auto key = "tab" + std::to_string(i + 1) + "Button";
            if (i)
                last.bounds.x += last.bounds.width;
            auto off = ReadPanelButton(game_, cfg_, key + "1", last, i == 0, false);
            last = ReadPanelButton(game_, cfg_, key + "2", off, false, false);
            auto b = i == page_ ? last : off;
            b.value = FirstTab - i;
            buttons_.push_back(std::move(b));
        }
    }
    auto info = game_.shared_config_snapshot();
    buttons_.push_back(Nav(game_, cfg_, "Back", Back, {info.screen_width - 245, info.screen_height - 65, 220, 54},
                           "ta_backButton"));
    backdrop_.SetPage(page_ + 1);
}
void SlotsPage::Digits(const std::string &name, const std::string &str, int x, int y, int w, int h, int advance) {
    auto image = Art(name);
    if (!image || w <= 0 || h <= 0)
        return;
    for (char c : str) {
        const int d = c >= '0' && c <= '9' ? c - '0' : c == ':' ? 10 : c == '/' ? 11 : -1;
        if (d >= 0 && (d + 1) * w <= image->canvas_width)
            render::paint_texture(output_, *image, {d * w, 0, w, h}, {x, y});
        x += advance;
    }
}
void SlotsPage::CardArt(Presentation &p, const Card &c, int slot, bool selected) {
    auto r = c.rect;
    bool save_base = saving_ && data_.integer("baseChangeLoadSave", 1);
    auto base = Field(data_, save_base ? "filenameSaveBase" : "filenameLoadBase");
    if (slot == quick_)
        base = Field(data_, save_base ? "filenameQuickSaveBase" : "filenameQuickLoadBase", base);
    if (data_.integer("basePrintFlag", 0))
        Paint(output_, Art(base), r.x, r.y);
    const auto &v = c.preview;
    if (c.corrupt)
        Paint(output_, Art(Field(data_, "fileNameError")), r.x + data_.integer("errorPrintX", 0),
              r.y + data_.integer("errorPrintY", 0));
    if (c.exists && !c.corrupt) {
        Paint(output_, c.thumbnail, r.x + data_.integer("picPrintX", 0), r.y + data_.integer("picPrintY", 0));
        if (data_.integer("saveTimePrintFlag", 1)) {
            auto t = v.time;
            const auto time =
                Dig(t[0], 4) + "/" + Dig(t[1], 2) + "/" + Dig(t[2], 2) + " " + Dig(t[3], 2) + ":" + Dig(t[4], 2);
            Digits(Field(data_, "fileNameSaveTimeFont", "ta_sl_font"), time,
                   r.x + data_.integer("saveTimePrintX", 0), r.y + data_.integer("saveTimePrintY", 0),
                   data_.integer("saveTimeFontSizeX", 10), data_.integer("saveTimeFontSizeY", 10),
                   data_.integer("saveTimeFontNextX", 10));
        }
        if (data_.integer("textPrintFlag", 0)) {
            auto summary = p.text.Decode(v.summary);
            const int left = data_.integer("textPrintX", 0), top = data_.integer("textPrintY", 0),
                      size = std::clamp(data_.integer("textFontSize", 12), 8, 64);
            const int lines = std::clamp(data_.integer("textPrintNumber", 1), 1, 4);
            for (int i = 0; i < lines && !summary.empty(); ++i) {
                const int dy = top + i * data_.integer("textNextY", 30);
                if (i && dy + size > r.height)
                    break;
                const auto count =
                    p.FittingText(summary, size, std::max(1, r.width - left), data_.integer("textSpaceX", 0));
                if (!count)
                    break;
                p.Label(output_, summary.substr(0, count), r.x + left, r.y + dy, size, Ink(data_, "textColor"),
                        r.width - left);
                summary.erase(0, count);
            }
        }
        if (data_.integer("addPicPrintFlag", 0) && v.artwork >= 0) {
            auto a = Art(Field(data_, "fileNameAddPic", "ta_sl_font"));
            int w = std::clamp(data_.integer("addPicSizeX", 16), 1, 4096),
                h = std::clamp(data_.integer("addPicSizeY", 16), 1, 4096),
                cols = std::clamp(data_.integer("addPicMultiNumberX", 1), 1, 4096);
            if (a && v.artwork < 65536)
                render::paint_texture(
                    output_, *a, {v.artwork % cols * w, v.artwork / cols * h, w, h},
                    {r.x + data_.integer("addPicPrintX", 0), r.y + data_.integer("addPicPrintY", 0)});
        }
        if (slot == last_ && cfg_.integer("lastSelectFlag", 0)) {
            auto art = Art(Field(data_, "filenameLastSave"));
            if (art)
                render::paint_texture(
                    output_, *art, {0, 0, data_.integer("lastSaveSizeX", 16), data_.integer("lastSaveSizeY", 16)},
                    {r.x + data_.integer("lastSavePrintX", 0), r.y + data_.integer("lastSavePrintY", 0)});
        }
    }
    if (c.exists && !c.corrupt && data_.integer("serialPrintFlag", 0)) {
        const int places = std::clamp(data_.integer("serialNumberKeta", 2), 1, 4);
        const int advance = data_.integer("serialFontNextX", data_.integer("serialFontSizeX", 12));
        const auto number =
            Dig(slot + 1,
                data_.integer("logPrintFlag", 0) && data_.integer("logSerialUpZeroPrintFlag", 0) ? places : 1);
        Digits(Field(data_, "fileNameSerialNumberFont", "ta_sl_font"), number,
               r.x + data_.integer("serialPrintX", 0) + std::max(0, places - int(number.size())) * advance,
               r.y + data_.integer("serialPrintY", 0), data_.integer("serialFontSizeX", 12),
               data_.integer("serialFontSizeY", 12), advance);
    }
    if (selected) {
        Rect area{r.x + data_.integer("selectPrintX", 0), r.y + data_.integer("selectPrintY", 0),
                  data_.integer("selectSizeX", r.width), data_.integer("selectSizeY", r.height)};
        auto cursor = Art(Field(data_, saving_ ? (c.exists ? "filenameOverwriteCursor" : "filenameSaveCursor")
                                               : "filenameLoadCursor"));
        if (cursor)
            render::paint_texture(output_, *cursor, {0, 0, area.width, area.height}, {area.x, area.y});
        else
            render::paint_rectangle(output_, area, {230, 0, 255},
                                    std::clamp(data_.integer("selectPercent", 50), 0, 100));
    }
}
const Surface &SlotsPage::Frame(Presentation &p, uint32_t ms, const scene::InputState &input, int focus) {
    output_ = backdrop_.Frame(ms, input);
    for (int i = 0; i < int(cards_.size()); ++i)
        CardArt(p, cards_[i], page_ * rows_ * columns_ + i, overwrite_ < 0 && focus == i && buttons_[i].enabled);
    if (cfg_.integer("pagePrintFlag", 0))
        Digits(Field(cfg_, "fileNamePageFont", "ta_font_sl3"),
               Dig(page_ + 1,
                   cfg_.integer("pageUpZeroPrintFlag", 0) ? std::clamp(cfg_.integer("pageKeta", 2), 1, 4) : 1),
               cfg_.integer("pagePrintX", 0), cfg_.integer("pagePrintY", 0), cfg_.integer("pageFontSizeX", 21),
               cfg_.integer("pageFontSizeY", 27), cfg_.integer("pageFontNextX", 21));
    if (overwrite_ >= 0) {
        p.PaintButtons(output_, buttons_, -1);
        Paint(output_, Art(Field(cfg_, "filenameDialog", "ta_dialog_save")), cfg_.integer("dialogX", 331),
              cfg_.integer("dialogY", 277));
    }
    return output_;
}
bool SlotsPage::BackOverlay() {
    if (overwrite_ < 0)
        return false;
    overwrite_ = -1;
    return true;
}
bool SlotsPage::Select(int value, int &slot) {
    slot = -1;
    if (value == Back)
        return true;
    if (value == Cancel) {
        overwrite_ = -1;
        return false;
    }
    if (value == Accept) {
        slot = overwrite_;
        overwrite_ = -1;
        last_ = slot;
        return false;
    }
    if (value < 0) {
        page_ = std::clamp(value == Up ? page_ - 1 : value == Down ? page_ + 1 : FirstTab - value, 0, pages_ - 1);
        Refresh();
        return false;
    }
    const int i = value - page_ * columns_ * rows_;
    if (i < 0 || i >= int(cards_.size()) || !buttons_[i].enabled)
        return false;
    if (saving_ && cards_[i].exists && cfg_.integer("warningPrintFlag", 1)) {
        overwrite_ = value;
        return false;
    }
    slot = value;
    last_ = value;
    return false;
}

BacklogPage::BacklogPage(GameSession &g, Presentation &p)
    : game_(g), cfg_(Load(g, "backlog.xtx")), backdrop_(g, cfg_, nnn::RuntimeMode::Backlog),
      visible_(std::clamp(cfg_.integer("printLines", 15), 1, 64)), x_(cfg_.integer("printX", 110)),
      step_(std::clamp(cfg_.integer("nextY", 24), 8, 120)),
      font_(std::clamp(cfg_.integer("fontSize", 24), 8, 100)) {
    y_ = cfg_.integer("printY", 32) + step_ * 3;
    const auto print = Load(g, "printmessage.xtx");
    const int gap = std::clamp(print.integer("logPrintCR", 1), 0, 8);
    for (const auto &entry : g.backlog()) {
        if (entry.color < 0)
            for (int i = 0; i < gap; ++i)
                lines_.emplace_back();
        Line row;
        row.jump = entry.jump_id;
        for (const auto &v : entry.voices)
            if (!v.empty() && row.voices.size() < size_t(std::clamp(cfg_.integer("voiceMultiCount", 1), 1, 8)))
                row.voices.push_back(v);
        if (entry.color >= 0)
            row.color = {Uint8(entry.color >> 16), Uint8(entry.color >> 8), Uint8(entry.color), 255};
        auto body = p.text.Decode(entry.text, entry.configuration_text);
        auto name = p.text.Decode(entry.speaker, entry.configuration_text);
        if (!name.empty()) {
            if (body.rfind(name, 0) == 0) {
                size_t start = name.size();
                if (start < body.size() && body[start] == '\r')
                    ++start;
                if (start < body.size() && body[start] == '\n')
                    ++start;
                body.erase(0, start);
            }
            row.text = name;
            lines_.push_back(row);
            row.jump = 0;
            row.voices.clear();
        }
        body.erase(std::remove(body.begin(), body.end(), '\r'), body.end());
        std::istringstream paragraphs(body);
        for (std::string line; std::getline(paragraphs, line);) {
            do {
                auto count =
                    p.FittingText(line, font_,
                                  std::max(1, g.shared_config_snapshot().screen_width - x_ -
                                                  std::max(font_, g.shared_config_snapshot().screen_width / 10)),
                                  cfg_.integer("space", 1));
                row.text = line.substr(0, count);
                lines_.push_back(row);
                line.erase(0, count);
                row.jump = 0;
                row.voices.clear();
            } while (!line.empty());
        }
    }
    first_ = std::max(0, int(lines_.size()) - visible_);
    Layout();
}
void BacklogPage::Layout() {
    buttons_.clear();
    auto sz = game_.shared_config_snapshot();
    for (int i = 0; i < visible_ && first_ + i < int(lines_.size()); ++i) {
        auto &line = lines_[first_ + i];
        const int y = y_ + i * step_;
        if (!line.voices.empty() && cfg_.integer("voiceFlag", 1)) {
            Button b;
            b.value = i * 2;
            b.bounds = {x_ + cfg_.integer("voicePrintX", -font_), y + cfg_.integer("voicePrintY", 0),
                        cfg_.integer("voiceSizeX", font_), cfg_.integer("voiceSizeY", font_)};
            b.art = SystemTexture(game_, Field(cfg_, "filenameVoice", "ta_backlogvoice"));
            b.text = "♪";
            buttons_.push_back(std::move(b));
        }
        if (line.jump) {
            Button b;
            b.value = i * 2 + 1;
            b.bounds = {x_ + cfg_.integer("jumpPrintX", -font_), y + cfg_.integer("jumpPrintY", 0),
                        cfg_.integer("jumpSizeX", font_), cfg_.integer("jumpSizeY", font_)};
            if (!line.voices.empty() && !cfg_.field("jumpPrintX"))
                b.bounds.x = std::max(0, x_ + cfg_.integer("voicePrintX", -font_) - b.bounds.width);
            b.art = SystemTexture(game_, Field(cfg_, "filenameJump"));
            b.text = "⇒";
            buttons_.push_back(std::move(b));
        }
    }
    const int w = cfg_.integer("updownArrowSizeX", font_), h = cfg_.integer("updownArrowSizeY", font_);
    if (first_ > 0)
        buttons_.push_back(
            Nav(game_, cfg_, "upArrow", Up, {(sz.screen_width - w) / 2, y_ - step_, w, h}, "ta_up_bt01"));
    if (first_ + visible_ < int(lines_.size()))
        buttons_.push_back(Nav(game_, cfg_, "downArrow", Down,
                               {(sz.screen_width - w) / 2, y_ + visible_ * step_, w, h}, "ta_down_bt01"));
    const auto back = cfg_.field("BackFileName") ? cfg_ : Load(game_, "load.xtx");
    buttons_.push_back(
        Nav(game_, back, "Back", Back, {sz.screen_width - 245, sz.screen_height - 65, 220, 54}, "ta_backButton"));
}
void BacklogPage::Scroll(int delta) {
    first_ = std::clamp(first_ + delta, 0, std::max(0, int(lines_.size()) - visible_));
    Layout();
}
bool BacklogPage::Select(int value) {
    if (value == Back)
        return true;
    if (value == Up || value == Down) {
        Scroll(value == Up ? -1 : 1);
        return false;
    }
    const int row = first_ + value / 2;
    if (row < 0 || row >= int(lines_.size()))
        return false;
    auto &line = lines_[row];
    if (value % 2 && line.jump) {
        auto checkpoint = game_.backlog_jump(line.jump);
        return game_.restore_backlog_jump(line.jump, checkpoint.journal_cursor);
    }
    if (!line.voices.empty()) {
        game_.audio().replay_backlog_voice(line.voices[line.next]);
        line.next = (line.next + 1) % line.voices.size();
    }
    return false;
}
const Surface &BacklogPage::Frame(Presentation &p, uint32_t ms, const scene::InputState &input) {
    output_ = backdrop_.Frame(ms, input);
    if (cfg_.integer("titlePicPrintFlag", 0))
        Paint(output_, SystemTexture(game_, Field(cfg_, "titlePicFileName", "ta_backlog_title")),
              cfg_.integer("titlePicPrintX", 0), cfg_.integer("titlePicPrintY", 0));
    if (cfg_.integer("titlePrintFlag", 1))
        p.Label(output_, p.text.Decode(Field(cfg_, "titleMessage"), true), cfg_.integer("titlePrintX", x_),
                cfg_.integer("titlePrintY", y_ - 3 * step_), font_, {255, 255, 255, 255});
    for (int i = 0; i < visible_ && first_ + i < int(lines_.size()); ++i) {
        auto &row = lines_[first_ + i];
        p.Label(output_, row.text, x_, y_ + i * step_, font_, row.color);
    }
    return output_;
}
} // namespace emberfall::sdl
