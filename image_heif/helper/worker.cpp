#include "primary.hpp"
#include <libde265/de265.h>
#include <algorithm>
#include <array>
#include <exception>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <new>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {
using namespace heic;
constexpr size_t request_size = 35;
constexpr size_t reply_size = 20;
constexpr size_t facts_size = 10;
constexpr size_t limit_size = 38;
using Request = std::array<uint8_t, request_size>;

bool read_exact(std::span<uint8_t> bytes) {
    while (!bytes.empty()) {
        auto n = read(STDIN_FILENO, bytes.data(), bytes.size());
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        bytes = bytes.subspan(n);
    }
    return true;
}

uint64_t number(const uint8_t* field, size_t count) {
    uint64_t value = 0;
    for (size_t i = 0; i < count; ++i) value = (value << 8) | field[i];
    return value;
}

void put(uint64_t value, size_t count) {
    while (count) std::putchar((value >> (8 * --count)) & 255);
}

struct Reply {
    const Request& request;
    const Primary& source;

    void header(uint32_t size, uint8_t status) const {
        put(size, 4);
        std::fwrite(request.data(), 1, 11, stdout);
        put(status, 1);
        put(source.visited(), 8);
    }

    void success(size_t samples) const {
        header(reply_size + facts_size + samples, 0);
        put(source.width(), 4);
        put(source.height(), 4);
        put(source.depth(), 1);
        put(source.alpha(), 1);
    }

    void limit(uint8_t kind, uint64_t allowed, uint64_t asked) const {
        header(limit_size, 1);
        put(6, 1);
        put(kind, 1);
        put(allowed, 8);
        put(asked, 8);
    }

    void refuse(Refusal reason) const {
        uint8_t status = 1, code = 0;
        switch (reason) {
        case Refusal::visited: return limit(3, source.budget(), source.asked());
        case Refusal::allocation: status = 2; code = 1; break;
        case Refusal::internal: status = 2; code = 2; break;
        case Refusal::damaged: code = 1; break;
        case Refusal::unsupported_item: code = 3; break;
        case Refusal::avif: code = 128; break;
        case Refusal::sequence: code = 129; break;
        case Refusal::depth: code = 130; break;
        case Refusal::decoder: code = 131; break;
        case Refusal::security: code = 132; break;
        case Refusal::none: std::terminate();
        }
        header(reply_size + 1, status);
        put(code, 1);
    }
};

struct Plane {
    const uint8_t* bytes;
    size_t stride, width, height;
};

Refusal planes(heif_image* image, const Primary& source, std::span<Plane> output) {
    if (heif_image_get_colorspace(image) != heif_colorspace_YCbCr ||
        heif_image_get_chroma_format(image) != heif_chroma_420 ||
        heif_image_is_premultiplied_alpha(image)) return Refusal::unsupported_item;
    if (bool(heif_image_has_channel(image, heif_channel_Alpha)) != source.alpha())
        return Refusal::damaged;
    constexpr heif_channel channels[]{heif_channel_Y, heif_channel_Cb,
                                      heif_channel_Cr, heif_channel_Alpha};
    for (size_t i = 0; i < output.size(); ++i) {
        const auto channel = channels[i];
        if (heif_image_get_bits_per_pixel_range(image, channel) != 8 ||
            heif_image_get_bits_per_pixel(image, channel) != 8) return Refusal::depth;
        const int scale = i == 1 || i == 2 ? 2 : 1;
        const int w = (source.width() + scale - 1) / scale;
        const int h = (source.height() + scale - 1) / scale;
        size_t stride = 0;
        auto* bytes = heif_image_get_plane_readonly2(image, channel, &stride);
        if (!bytes || stride < size_t(w) || heif_image_get_width(image, channel) != w ||
            heif_image_get_height(image, channel) != h) return Refusal::damaged;
        output[i] = {bytes, stride, size_t(w), size_t(h)};
    }
    return Refusal::none;
}

bool process(Primary& source, std::span<const uint8_t> input, const Request& request) {
    const Reply reply{request, source};
    const auto pixels = number(request.data() + 19, 8);
    const auto reply_max = number(request.data() + 27, 8);
    if (request[2] == 1) {
        auto reason = source.probe(input);
        if (reason != Refusal::none) {
            reply.refuse(reason);
            return false;
        }
    }

    const uint64_t w = source.width(), h = source.height();
    if (w * h > std::min(pixels, max_pixels)) {
        reply.limit(5, std::min(pixels, max_pixels), w * h);
        return false;
    }
    if (request[2] == 1) {
        reply.success(0);
        return true;
    }
    if (source.depth() != 8) {
        reply.refuse(Refusal::depth);
        return false;
    }
    const auto samples = w * h * (1 + source.alpha()) + 2 * ((w + 1) / 2) * ((h + 1) / 2);
    const auto size = reply_size + facts_size + samples;
    if (size > reply_max) {
        reply.limit(6, reply_max, size);
        return false;
    }

    auto result = source.decode();
    if (auto* reason = std::get_if<Refusal>(&result)) {
        reply.refuse(*reason);
        return false;
    }
    Plane storage[4];
    auto output = std::span(storage).first(source.alpha() ? 4 : 3);
    auto reason = planes(std::get<Image>(result).get(), source, output);
    if (reason != Refusal::none) {
        reply.refuse(reason);
        return false;
    }
    reply.success(samples);
    for (auto plane : output) {
        for (size_t row = 0; row < plane.height; ++row) {
            if (std::fwrite(plane.bytes + row * plane.stride, 1, plane.width, stdout)
                != plane.width) return false;
        }
    }
    return true;
}

int serve() {
    std::unique_ptr<uint8_t[]> input;
    size_t length = 0;
    Primary source;
    for (uint64_t id = 1; ; ++id) {
        uint8_t prefix[4];
        ssize_t n;
        do n = read(STDIN_FILENO, prefix, sizeof(prefix)); while (n < 0 && errno == EINTR);
        if (n == 0) return 0;
        if (n < 0 || !id || !read_exact(std::span(prefix).subspan(n))) return 2;
        const auto size = number(prefix, 4);
        const bool probe = id == 1;
        if (probe ? (size <= request_size || size > request_size + max_input)
                  : size != request_size) return 2;
        Request request;
        if (!read_exact(request) || request[0] != 1 || request[1] != 2 ||
            request[2] != (probe ? 1 : 2) || number(request.data() + 3, 8) != id ||
            number(request.data() + 27, 8) < limit_size) return 2;
        source.begin_request(number(request.data() + 11, 8));
        bool success = false;
        try {
            if (probe) {
                length = size - request_size;
                input = std::make_unique_for_overwrite<uint8_t[]>(length);
                if (!read_exact({input.get(), length})) return 2;
            }
            int queued = 0;
            if (ioctl(STDIN_FILENO, FIONREAD, &queued) == 0 && queued) return 2;
            success = process(source, {input.get(), length}, request);
        } catch (const std::bad_alloc&) {
            Reply{request, source}.refuse(Refusal::allocation);
        }
        if (std::fflush(stdout) || std::ferror(stdout)) return 3;
        if (!success) return 0;
    }
}
}

int main(int argc, char**) {
    if (argc != 1 || std::strcmp(heif_get_version(), "1.23.7") ||
        std::strcmp(de265_get_version(), "1.1.3") ||
        heif_init(nullptr).code != heif_error_Ok) return 3;
    int status = serve();
    heif_deinit();
    return status;
}
