#include "primary.hpp"
#include <libheif/heif_items.h>
#include <libheif/heif_sequences.h>
#include <string_view>

namespace heic {
template<class T, class Free>
static auto own(T* ptr, Free release) {
    return std::unique_ptr<T, Free>(ptr, release);
}

static Refusal refusal(heif_error error) {
    if (error.code == heif_error_Memory_allocation_error ||
        error.subcode == heif_suberror_Security_limit_exceeded)
        return Refusal::limit;
    if (error.subcode == heif_suberror_Unsupported_bit_depth)
        return Refusal::depth;
    if (error.subcode == heif_suberror_No_matching_decoder_installed)
        return Refusal::decoder;
    if (error.code == heif_error_Unsupported_feature)
        return Refusal::unsupported_item;
    return Refusal::damaged;
}

// A complete primary item may precede a truncated secondary item in the same mdat.
static bool complete_boxes(std::span<const uint8_t> bytes) {
    auto number = [](std::span<const uint8_t> field) {
        uint64_t value = 0;
        for (auto byte : field) value = (value << 8) | byte;
        return value;
    };
    while (!bytes.empty()) {
        if (bytes.size() < 8) return false;
        uint64_t length = number(bytes.first(4));
        if (length == 0) return true;
        if (length == 1) {
            if (bytes.size() < 16) return false;
            length = number(bytes.subspan(8, 8));
            if (length < 16) return false;
        }
        if (length < 8 || length > bytes.size()) return false;
        bytes = bytes.subspan(length);
    }
    return true;
}

Result primary(std::span<const uint8_t> input) {
    if (input.size() > 64 * 1024 * 1024) return Refusal::limit;
    if (input.size() < 16 || !complete_boxes(input)) return Refusal::damaged;

    const auto size = static_cast<int>(input.size());
    heif_brand2* raw_brands = nullptr;
    int count = 0;
    auto error = heif_list_compatible_brands(input.data(), size, &raw_brands, &count);
    if (error.code != heif_error_Ok) return refusal(error);
    auto brands = own(raw_brands, heif_free_list_of_compatible_brands);
    const auto major = heif_read_main_brand(input.data(), size);
    for (int i = -1; i < count; ++i) {
        switch (i < 0 ? major : raw_brands[i]) {
        case heif_brand2_avif:
        case heif_brand2_avis:
            return Refusal::avif;
        case heif_brand2_msf1:
        case heif_brand2_hevc:
        case heif_brand2_hevx:
        case heif_brand2_hevm:
        case heif_brand2_hevs:
            return Refusal::sequence;
        }
    }

    auto ctx = own(heif_context_alloc(), heif_context_free);
    if (!ctx) return Refusal::limit;
    auto* limits = heif_context_get_security_limits(ctx.get());
    limits->max_image_size_pixels = 64'000'000;
    limits->max_total_memory = 512 * 1024 * 1024;
    limits->max_memory_block_size = limits->max_total_memory;
    heif_context_set_max_decoding_threads(ctx.get(), 0);
    error = heif_context_read_from_memory_without_copy(
        ctx.get(), input.data(), input.size(), nullptr);
    if (error.code != heif_error_Ok) return refusal(error);
    if (heif_context_has_sequence(ctx.get())) return Refusal::sequence;

    heif_image_handle* raw_handle = nullptr;
    error = heif_context_get_primary_image_handle(ctx.get(), &raw_handle);
    if (error.code != heif_error_Ok) return refusal(error);
    auto handle = own(raw_handle, heif_image_handle_release);
    const auto id = heif_image_handle_get_item_id(handle.get());
    const auto type = heif_item_get_item_type(ctx.get(), id);
    if (type == heif_item_type_av01) return Refusal::avif;
    if (type != heif_item_type_hvc1) return Refusal::unsupported_item;
    const auto depth = heif_image_handle_get_luma_bits_per_pixel(handle.get());
    if (depth != 8 && depth != 10) return Refusal::depth;

    const heif_decoder_descriptor* decoder = nullptr;
    if (heif_get_decoder_descriptors(heif_compression_HEVC, &decoder, 1) != 1)
        return Refusal::decoder;
    const char* name = heif_decoder_descriptor_get_id_name(decoder);
    if (!name || std::string_view(name) != "libde265") return Refusal::decoder;

    auto options = own(heif_decoding_options_alloc(), heif_decoding_options_free);
    if (!options) return Refusal::limit;
    options->decoder_id = name;
    options->num_codec_threads = 1;
    options->strict_decoding = 1;
    options->output_image_nclx_profile_passthrough = 1;
    heif_image* raw_image = nullptr;
    error = heif_decode_image(handle.get(), &raw_image, heif_colorspace_undefined,
                              heif_chroma_undefined, options.get());
    Image image(raw_image, heif_image_release);
    if (error.code != heif_error_Ok) return refusal(error);
    if (!image ||
        heif_image_get_primary_width(image.get()) != heif_image_handle_get_width(handle.get()) ||
        heif_image_get_primary_height(image.get()) != heif_image_handle_get_height(handle.get()))
        return Refusal::damaged;
    return image;
}
}
