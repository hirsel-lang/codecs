#pragma once

#include <libheif/heif.h>
#include <memory>
#include <span>
#include <variant>

namespace heic {
enum class Refusal { damaged, limit, decoder, avif, sequence, unsupported_item, depth };
using Image = std::unique_ptr<heif_image, decltype(&heif_image_release)>;
using Result = std::variant<Image, Refusal>;

Result primary(std::span<const uint8_t> input);
}
