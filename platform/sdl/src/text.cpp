#include "emberfall/sdl_text.hpp"
#include "nnn/resource_path.hpp"
#include <iconv.h>
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace emberfall::sdl {
namespace {

std::optional<std::string> Convert(std::string_view bytes, const char *from, const char *to) {
    if (bytes.empty()) return std::string{};
    std::string result(bytes.size() * 4 + 4, '\0');
    auto codec = iconv_open(to, from);
    if (codec == (iconv_t)-1) throw std::runtime_error(std::string("Cannot open character set ") + from + " / " + to);
    char *in = const_cast<char *>(bytes.data()), *out = result.data();
    size_t left = bytes.size(), room = result.size();
    const auto converted = iconv(codec, &in, &left, &out, &room);
    iconv_close(codec);
    if (converted == size_t(-1) || left) return std::nullopt;
    result.resize(result.size() - room);
    return result;
}
} // namespace

GameText::GameText(const std::filesystem::path &root) {
    const auto path = nnn::resource::find_file(root, "sjis_ext.bin");
    if (path.empty()) return;
    const auto size = std::filesystem::file_size(path);
    if (size % 2 || size > 2 * 59 * 58) throw std::runtime_error("Invalid sjis_ext.bin length");
    std::ifstream file(path, std::ios::binary);
    for (size_t i = 0; i < size; i += 2) {
        uint8_t word[2];
        if (!file.read(reinterpret_cast<char *>(word), 2)) throw std::runtime_error("Cannot read sjis_ext.bin");
        tunnel_.push_back(word[0] | (word[1] << 8));
    }
}

std::optional<std::string> GameText::Filename(const std::string &utf8) {
    return Convert(utf8, "UTF-8", "CP932");
}

// Tunnel numbering follows the upstream SjisTunnelDecoder and its MIT-licensed
// VNTranslationTools mapping (see THIRD_PARTY_NOTICES.md).
// The Android player's SjisTunnelDecoder uses 58 low bytes per lead in SPT
// dialogue and the older 59-byte numbering in translated configuration files.
std::string GameText::Decode(std::string_view bytes, bool configuration) const {
    std::string result;
    size_t ordinary = 0;
    auto append = [&](size_t end) {
        if (end > ordinary) result += Convert(bytes.substr(ordinary, end - ordinary), "CP932", "UTF-8").value_or("�");
    };
    for (size_t i = 0; i + 1 < bytes.size(); ++i) {
        unsigned high = uint8_t(bytes[i]);
        if (!nnn::resource::cp932_lead(high)) continue;
        const unsigned low = uint8_t(bytes[++i]);
        if (low >= 0x40 || tunnel_.empty()) continue;
        append(i - 1);
        int column = int(low) - 1;
        for (unsigned reserved : {9U, 10U, 13U, 32U, 44U}) {
            if (configuration && reserved == 44) continue;
            if (low == reserved) { column = -1; break; }
            if (low > reserved) --column;
        }
        const unsigned row = high < 0xa0 ? high - 0x81 : 31 + high - 0xe0;
        const auto index = row * (configuration ? 59 : 58) + column;
        if (column < 0 || index >= tunnel_.size()) result += "�";
        else {
            const char utf16[] = {char(tunnel_[index]), char(tunnel_[index] >> 8)};
            result += Convert({utf16, 2}, "UTF-16LE", "UTF-8").value_or("�");
        }
        ordinary = i + 1;
    }
    append(bytes.size());
    return result;
}
} // namespace emberfall::sdl
