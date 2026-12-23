#include "../primary.hpp"
#include <libde265/de265.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>

using Bytes = std::vector<uint8_t>;

static Bytes read(const char* path) {
    std::ifstream file(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(file), {});
}

static heic::Result primary(std::span<const uint8_t> data) {
    heic::Primary source;
    source.begin_request(UINT64_MAX);
    auto error = source.probe(data);
    if (error != heic::Refusal::none) return error;
    source.begin_request(UINT64_MAX);
    return source.decode();
}

static bool check(const Bytes& input, std::span<const uint8_t> expected, int w, int h) {
    using namespace heic;
    auto result = primary(input);
    if (auto* error = std::get_if<Refusal>(&result)) {
        std::cerr << "Unexpected refusal " << static_cast<int>(*error) << '\n';
        return false;
    }
    const auto* image = std::get<Image>(result).get();
    if (heif_image_get_colorspace(image) != heif_colorspace_YCbCr ||
        heif_image_get_chroma_format(image) != heif_chroma_420) return false;
    for (auto channel : {heif_channel_Y, heif_channel_Cb, heif_channel_Cr, heif_channel_Alpha}) {
        if (channel == heif_channel_Alpha && !heif_image_has_channel(image, channel)) break;
        bool chroma = channel == heif_channel_Cb || channel == heif_channel_Cr;
        int width = chroma ? (w + 1) / 2 : w;
        int height = chroma ? (h + 1) / 2 : h;
        size_t stride = 0;
        const auto* plane = heif_image_get_plane_readonly2(image, channel, &stride);
        if (!plane || heif_image_get_bits_per_pixel_range(image, channel) != 8 ||
            heif_image_get_width(image, channel) != width ||
            heif_image_get_height(image, channel) != height ||
            stride < size_t(width)) return false;
        for (int row = 0; row < height; ++row) {
            if (expected.size() < size_t(width) ||
                std::memcmp(plane + row * stride, expected.data(), width)) {
                std::cerr << "Mismatch in plane " << channel << " row " << row << '\n';
                return false;
            }
            expected = expected.subspan(width);
        }
    }
    if (!expected.empty()) return false;
    auto refused = [](std::span<const uint8_t> data, Refusal reason) {
        auto actual = primary(data);
        return std::get_if<Refusal>(&actual) && std::get<Refusal>(actual) == reason;
    };
    if (!refused(std::span(input).first(input.size() / 2), Refusal::damaged)) return false;
    auto altered = input;
    altered.insert(altered.end(), {0, 0, 0, 9, 'm', 'd', 'a', 't'});
    if (!refused(altered, Refusal::damaged)) return false;
    altered[input.size() + 3] = 1;
    altered.insert(altered.end(), {0, 0, 0, 1, 0, 0, 0, 16});
    if (!refused(altered, Refusal::damaged)) return false;
    altered.resize(input.size());
    std::copy_n("avif", 4, altered.begin() + 8);
    if (!refused(altered, Refusal::avif)) return false;
    std::copy_n("hevc", 4, altered.begin() + 8);
    return refused(altered, Refusal::sequence);
}

int main(int argc, char** argv) {
    if (argc != 5 || std::strcmp(heif_get_version(), "1.23.7") ||
        std::strcmp(de265_get_version(), "1.1.3") ||
        heif_init(nullptr).code != heif_error_Ok) return 2;
    bool ok = check(read(argv[1]), read(argv[2]), std::atoi(argv[3]), std::atoi(argv[4]));
    heif_deinit();
    return ok ? 0 : 1;
}
