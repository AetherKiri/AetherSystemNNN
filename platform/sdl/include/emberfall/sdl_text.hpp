#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace emberfall::sdl {

class GameText {
public:
    explicit GameText(const std::filesystem::path &root);
    std::string Decode(std::string_view bytes, bool configuration = false) const;
    static std::optional<std::string> Filename(const std::string &utf8);

private:
    std::vector<uint16_t> tunnel_;
};

} // namespace emberfall::sdl
