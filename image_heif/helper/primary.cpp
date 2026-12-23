#include "primary.hpp"
#include <libheif/heif_items.h>
#include <libheif/heif_sequences.h>
#include <libheif/heif_properties.h>
#include <algorithm>
#include <array>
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
    if (!heif_context_is_top_level_image_ID(context.get(), id)) return Refusal::damaged;
    auto result = item(id, false);
    if (result != Refusal::none) return result;
    result = geometry(id);
    if (result != Refusal::none) return result;
    result = profile();
    if (result != Refusal::none) return result;
    if (heif_image_handle_is_premultiplied_alpha(handle.get())) return Refusal::premultiplied;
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

Result Primary::decode(bool rgba, uint64_t pixels) {
    heif_context_get_security_limits(context.get())->max_image_size_pixels =
        std::min(pixels, max_pixels);
    auto options = own(heif_decoding_options_alloc(), heif_decoding_options_free);
    if (!options) return Refusal::allocation;
    options->decoder_id = decoder;
    options->num_codec_threads = 1;
    options->strict_decoding = 1;
    options->output_image_nclx_profile_passthrough = 1;
    const auto layout = depth() == 10 ? heif_chroma_interleaved_RRGGBBAA_LE
                                     : heif_chroma_interleaved_RGBA;
    heif_image* raw_image = nullptr;
    auto error = heif_decode_image(handle.get(), &raw_image,
        rgba ? heif_colorspace_RGB : heif_colorspace_undefined,
        rgba ? layout : heif_chroma_undefined, options.get());
    Image image(raw_image, heif_image_release);
    if (requested) return Refusal::visited;
    if (error.code != heif_error_Ok) return refusal(error);
    if (!image ||
        heif_image_get_primary_width(image.get()) != heif_image_handle_get_width(handle.get()) ||
        heif_image_get_primary_height(image.get()) != heif_image_handle_get_height(handle.get()))
        return Refusal::damaged;
    if (rgba && heif_image_is_premultiplied_alpha(image.get())) return Refusal::premultiplied;
    return image;
}

Refusal Primary::item(heif_item_id id, bool tile) {
    const auto type = heif_item_get_item_type(context.get(), id);
    if (type == heif_item_type_av01) return Refusal::avif;
    if (type == heif_item_type_hvc1) return Refusal::none;
    if (tile || type != heif_item_type_grid) return Refusal::unsupported_item;
    bool found = false;
    for (int i = 0; ; ++i) {
        uint32_t relation;
        heif_item_id* ids = nullptr;
        const auto count = heif_context_get_item_references(context.get(), id, i, &relation, &ids);
        auto refs = own(ids, [this](heif_item_id* p) { heif_release_item_references(context.get(), &p); });
        if (!count) break;
        if (relation != heif_fourcc('d','i','m','g')) continue;
        if (found) return Refusal::damaged;
        found = true;
        for (size_t j = 0; j < count; ++j) {
            auto result = item(ids[j], true);
            if (result != Refusal::none) return result;
        }
    }
    return found ? Refusal::none : Refusal::damaged;
}

Refusal Primary::geometry(heif_item_id id) {
    const auto* ctx = context.get();
    int w = heif_image_handle_get_ispe_width(handle.get());
    int h = heif_image_handle_get_ispe_height(handle.get());
    if (w <= 0 || h <= 0) return Refusal::damaged;
    display.coded_pixels = uint64_t(w) * h;
    display.right = w;
    display.bottom = h;
    std::array<unsigned, 4> edges{0,1,2,3};
    std::array<heif_property_id, 3> props;
    const int count = heif_item_get_transformation_properties(ctx, id, nullptr, 0);
    if (count < 0 || count > 3 ||
        heif_item_get_transformation_properties(ctx, id, props.data(), 3) != count)
        return Refusal::damaged;
    for (int i = 0; i < count; ++i) {
        const auto prop = props[i];
        switch (heif_item_get_property_type(ctx, id, prop)) {
        case heif_item_property_type_transform_rotation: {
            const int angle = heif_item_get_property_transform_rotation_ccw(ctx, id, prop);
            if (angle < 0 || angle > 270 || angle % 90) return Refusal::damaged;
            std::rotate(edges.begin(), edges.begin() + angle / 90, edges.end());
            if (angle % 180) std::swap(w, h);
            break;
        }
        case heif_item_property_type_transform_mirror: {
            const auto dir = heif_item_get_property_transform_mirror(ctx, id, prop);
            if (dir == heif_transform_mirror_direction_horizontal) std::swap(edges[0], edges[2]);
            else if (dir == heif_transform_mirror_direction_vertical) std::swap(edges[1], edges[3]);
            else return Refusal::damaged;
            break;
        }
        case heif_item_property_type_transform_crop: {
            int l, t, r, b;
            heif_item_get_property_transform_crop_borders(ctx, id, prop, w, h, &l, &t, &r, &b);
            if (l < 0 || t < 0 || r < 0 || b < 0 || l >= w - r || t >= h - b)
                return Refusal::damaged;
            int inset[4];
            inset[edges[0]] = l;
            inset[edges[1]] = t;
            inset[edges[2]] = r;
            inset[edges[3]] = b;
            display.left = inset[0];
            display.top = inset[1];
            display.right -= inset[2];
            display.bottom -= inset[3];
            w -= l + r;
            h -= t + b;
            break;
        }
        default: return Refusal::unsupported_item;
        }
    }
    if (w != width() || h != height()) return Refusal::damaged;
    // Index by which coded edges became the displayed left and top.
    constexpr uint8_t orientation[4][4]{{0,1,0,4},{5,0,8,0},{0,2,0,3},{6,0,7,0}};
    display.orientation = orientation[edges[0]][edges[1]];
    return Refusal::none;
}

Refusal Primary::profile() {
    display.icc_size = heif_image_handle_get_raw_color_profile_size(handle.get());
    if (display.icc_size) {
        display.colour = 2;
        return Refusal::none;
    }
    auto type = heif_image_handle_get_color_profile_type(handle.get());
    if (type == heif_color_profile_type_prof || type == heif_color_profile_type_rICC)
        return Refusal::damaged;
    heif_color_profile_nclx* raw = nullptr;
    auto error = heif_image_handle_get_nclx_color_profile(handle.get(), &raw);
    auto nclx = own(raw, heif_nclx_color_profile_free);
    if (error.code == heif_error_Color_profile_does_not_exist) return Refusal::none;
    if (error.code != heif_error_Ok) return refusal(error);
    if (nclx->transfer_characteristics != heif_transfer_characteristic_IEC_61966_2_1 &&
        nclx->transfer_characteristics != heif_transfer_characteristic_unspecified)
        return Refusal::colour;
    if (nclx->color_primaries == heif_color_primaries_SMPTE_EG_432_1) display.colour = 1;
    else if (nclx->color_primaries != heif_color_primaries_ITU_R_BT_709_5 &&
             nclx->color_primaries != heif_color_primaries_unspecified) return Refusal::colour;
    return Refusal::none;
}

Refusal Primary::profile_bytes(void* data) const {
    auto error = heif_image_handle_get_raw_color_profile(handle.get(), data);
    return error.code == heif_error_Ok ? Refusal::none : refusal(error);
}
}
