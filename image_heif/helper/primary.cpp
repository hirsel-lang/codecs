#include "primary.hpp"
#include <libheif/heif_items.h>
#include <libheif/heif_sequences.h>
#include <cstring>
#include <string_view>

namespace heic {
template<class T, class Free>
static auto own(T* ptr, Free release) {
    return std::unique_ptr<T, Free>(ptr, release);
}

static Refusal refusal(heif_error error) {
    if (error.subcode == heif_suberror_Security_limit_exceeded) return Refusal::security;
    if (error.code == heif_error_Memory_allocation_error) return Refusal::allocation;
    if (error.code == heif_error_Usage_error) return Refusal::internal;
    if (error.subcode == heif_suberror_Unsupported_bit_depth)
        return Refusal::depth;
    if (error.subcode == heif_suberror_No_matching_decoder_installed)
        return Refusal::decoder;
    if (error.code == heif_error_Unsupported_feature)
        return Refusal::unsupported_item;
    return Refusal::damaged;
}

bool Primary::read(void* dest, size_t count) {
    if (requested || count > bytes.size() - position) return false;
    if (count > cap - consumed) {
        requested = consumed + count;
        return false;
    }
    if (count) std::memcpy(dest, bytes.data() + position, count);
    consumed += count;
    position += count;
    return true;
}

static Refusal brand(uint32_t value) {
    switch (value) {
    case heif_brand2_avif:
    case heif_brand2_avis:
        return Refusal::avif;
    case heif_brand2_msf1:
    case heif_brand2_hevc:
    case heif_brand2_hevx:
    case heif_brand2_hevm:
    case heif_brand2_hevs:
        return Refusal::sequence;
    default:
        return Refusal::none;
    }
}

// A complete primary item may precede a truncated secondary item in the same mdat.
Refusal Primary::boxes() {
    auto number = [this](size_t size, uint64_t& value) {
        uint8_t field[8];
        if (!read(field, size)) return false;
        value = 0;
        for (size_t i = 0; i < size; ++i) value = (value << 8) | field[i];
        return true;
    };
    while (position < bytes.size()) {
        const size_t start = position;
        uint64_t length, type;
        if (!number(4, length) || !number(4, type)) return Refusal::damaged;
        if (length == 0) length = bytes.size() - start;
        else if (length == 1 && !number(8, length)) return Refusal::damaged;
        if (length < position - start || length > bytes.size() - start) return Refusal::damaged;
        const size_t end = start + length;
        if (type == heif_fourcc('f','t','y','p')) {
            if (end - position < 8 || (end - position) % 4) return Refusal::damaged;
            for (size_t i = 0; position < end; ++i) {
                uint64_t code;
                if (!number(4, code)) return Refusal::damaged;
                if (i == 1) continue; // minor version
                auto result = brand(code);
                if (result != Refusal::none) return result;
            }
        }
        position = end;
    }
    position = 0;
    return Refusal::none;
}

Refusal Primary::probe(std::span<const uint8_t> input) {
    if (input.size() > max_input) return Refusal::security;
    if (input.size() < 16) return Refusal::damaged;
    bytes = input;
    auto checked = boxes();
    if (requested) return Refusal::visited;
    if (checked != Refusal::none) return checked;

    static const heif_reader reader = [] {
        heif_reader r{};
        r.reader_api_version = 1;
        r.get_position = [](void* data) -> int64_t { return static_cast<Primary*>(data)->position; };
        r.read = [](void* dest, size_t count, void* data) {
            return static_cast<Primary*>(data)->read(dest, count) ? 0 : 1;
        };
        r.seek = [](int64_t offset, void* data) {
            auto& source = *static_cast<Primary*>(data);
            if (offset < 0 || size_t(offset) > source.bytes.size()) return 1;
            source.position = offset;
            return 0;
        };
        r.wait_for_file_size = [](int64_t size, void* data) {
            return size >= 0 && size_t(size) <= static_cast<Primary*>(data)->bytes.size()
                ? heif_reader_grow_status_size_reached : heif_reader_grow_status_size_beyond_eof;
        };
        return r;
    }();

    context.reset(heif_context_alloc());
    if (!context) return Refusal::allocation;
    auto* limits = heif_context_get_security_limits(context.get());
    limits->max_image_size_pixels = max_pixels;
    limits->max_total_memory = 512 * 1024 * 1024;
    limits->max_memory_block_size = limits->max_total_memory;
    heif_context_set_max_decoding_threads(context.get(), 0);
    auto error = heif_context_read_from_reader(context.get(), &reader, this, nullptr);
    if (requested) return Refusal::visited;
    if (error.code != heif_error_Ok) return refusal(error);
    if (heif_context_has_sequence(context.get())) return Refusal::sequence;

    heif_image_handle* raw_handle = nullptr;
    error = heif_context_get_primary_image_handle(context.get(), &raw_handle);
    if (error.code != heif_error_Ok) return refusal(error);
    handle.reset(raw_handle);
    if (width() <= 0 || height() <= 0) return Refusal::damaged;
    const auto id = heif_image_handle_get_item_id(handle.get());
    const auto type = heif_item_get_item_type(context.get(), id);
    if (type == heif_item_type_av01) return Refusal::avif;
    if (type != heif_item_type_hvc1) return Refusal::unsupported_item;
    bits = heif_image_handle_get_luma_bits_per_pixel(handle.get());
    has_alpha = heif_image_handle_has_alpha_channel(handle.get());
    if (bits != 8 && bits != 10) return Refusal::depth;

    const heif_decoder_descriptor* descriptor = nullptr;
    if (heif_get_decoder_descriptors(heif_compression_HEVC, &descriptor, 1) != 1)
        return Refusal::decoder;
    decoder = heif_decoder_descriptor_get_id_name(descriptor);
    if (!decoder || std::string_view(decoder) != "libde265") return Refusal::decoder;

    return requested ? Refusal::visited : Refusal::none;
}

Result Primary::decode() {
    auto options = own(heif_decoding_options_alloc(), heif_decoding_options_free);
    if (!options) return Refusal::allocation;
    options->decoder_id = decoder;
    options->num_codec_threads = 1;
    options->strict_decoding = 1;
    options->output_image_nclx_profile_passthrough = 1;
    heif_image* raw_image = nullptr;
    auto error = heif_decode_image(handle.get(), &raw_image, heif_colorspace_undefined,
                              heif_chroma_undefined, options.get());
    Image image(raw_image, heif_image_release);
    if (requested) return Refusal::visited;
    if (error.code != heif_error_Ok) return refusal(error);
    if (!image ||
        heif_image_get_primary_width(image.get()) != heif_image_handle_get_width(handle.get()) ||
        heif_image_get_primary_height(image.get()) != heif_image_handle_get_height(handle.get()))
        return Refusal::damaged;
    return image;
}
}
