#pragma once

#include <libheif/heif.h>
#include <memory>
#include <span>
#include <variant>

namespace heic {
constexpr size_t max_input = 64 * 1024 * 1024;
constexpr uint64_t max_pixels = 64'000'000;

enum class Refusal { none, damaged, allocation, internal, security, decoder, avif,
                     sequence, unsupported_item, depth, visited, colour, premultiplied };
using Image = std::unique_ptr<heif_image, decltype(&heif_image_release)>;
using Result = std::variant<Image, Refusal>;

struct Display {
    int left = 0, top = 0, right = 0, bottom = 0;
    uint8_t orientation = 1;
    uint8_t colour = 0;
    size_t icc_size = 0;
    uint64_t coded_pixels = 0;
};

class Primary {
    Display display;
    Refusal geometry(heif_item_id id);
    Refusal profile();
    Refusal item(heif_item_id id, bool tile);
    std::span<const uint8_t> bytes;
    size_t position = 0;
    uint64_t consumed = 0, cap = 0, requested = 0;
    int bits = 0;
    bool has_alpha = false;
    std::unique_ptr<heif_context, decltype(&heif_context_free)> context{nullptr, heif_context_free};
    std::unique_ptr<heif_image_handle, decltype(&heif_image_handle_release)> handle{
        nullptr, heif_image_handle_release};
    const char* decoder = nullptr;

    bool read(void* dest, size_t count);
    Refusal boxes();

public:
    Primary() = default;
    Primary(const Primary&) = delete;
    Primary& operator=(const Primary&) = delete;

    void begin_request(uint64_t remaining) {
        cap = remaining;
        consumed = requested = 0;
    }
    uint64_t visited() const { return consumed; }
    uint64_t budget() const { return cap; }
    uint64_t asked() const { return requested; }
    int width() const { return heif_image_handle_get_width(handle.get()); }
    int height() const { return heif_image_handle_get_height(handle.get()); }
    int depth() const { return bits; }
    bool alpha() const { return has_alpha; }

    Refusal probe(std::span<const uint8_t> input);
    const Display& facts() const { return display; }
    Refusal profile_bytes(void* data) const;
    Result decode(bool rgba = false, uint64_t pixels = max_pixels);
};
}
