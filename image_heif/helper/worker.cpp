#include "primary.hpp"
#include <libde265/de265.h>
#include <algorithm>
#include <array>
#include <exception>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string_view>
#include <sys/ioctl.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#include <unistd.h>

namespace {
using namespace heic;
constexpr size_t request_size = 35;
constexpr size_t reply_size = 20;
constexpr std::string_view build = "1.0.0/libheif-1.23.7/libde265-1.1.3";
static_assert(build.size() <= 255);
constexpr size_t facts_size = 32 + 1 + build.size();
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

    void probe(std::span<const uint8_t> profile) const {
        const auto& d = source.facts();
        header(reply_size + facts_size + profile.size(), 0);
        put(source.width(), 4);
        put(source.height(), 4);
        put(source.depth(), 1);
        put(source.alpha(), 1);
        put(d.orientation, 1);
        put(d.left, 4);
        put(d.top, 4);
        put(d.right, 4);
        put(d.bottom, 4);
        put(d.colour, 1);
        put(profile.size(), 4);
        if (!profile.empty()) std::fwrite(profile.data(), 1, profile.size(), stdout);
        put(build.size(), 1);
        std::fwrite(build.data(), 1, build.size(), stdout);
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
        case Refusal::colour: code = 133; break;
        case Refusal::premultiplied: code = 134; break;
        case Refusal::none: std::terminate();
        }
        header(reply_size + 1, status);
        put(code, 1);
    }
};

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
    const auto required = std::max(w * h, source.facts().coded_pixels);
    if (required > std::min(pixels, max_pixels)) {
        reply.limit(5, std::min(pixels, max_pixels), required);
        return false;
    }
    const auto probe = request[2] == 1;
    const auto icc = source.facts().icc_size;
    const auto size = reply_size + (probe ? facts_size + icc : w * h * 4);
    if (size > reply_max) {
        reply.limit(6, reply_max, size);
        return false;
    }
    if (probe) {
        std::unique_ptr<uint8_t[]> profile;
        if (icc) {
            profile = std::make_unique_for_overwrite<uint8_t[]>(icc);
            auto reason = source.profile_bytes(profile.get());
            if (reason != Refusal::none) {
                reply.refuse(reason);
                return false;
            }
        }
        reply.probe({profile.get(), icc});
        return true;
    }

    auto result = source.decode(true, pixels);
    if (auto* reason = std::get_if<Refusal>(&result)) {
        reply.refuse(*reason);
        return false;
    }
    auto* image = std::get<Image>(result).get();
    size_t stride = 0;
    const auto* rgba = heif_image_get_plane_readonly2(image, heif_channel_interleaved, &stride);
    const bool wide = source.depth() == 10;
    const auto layout = wide ? heif_chroma_interleaved_RRGGBBAA_LE : heif_chroma_interleaved_RGBA;
    if (!rgba || stride < w * (wide ? 8 : 4) || heif_image_get_chroma_format(image) != layout ||
        heif_image_get_bits_per_pixel_range(image, heif_channel_interleaved) != source.depth()) {
        reply.refuse(Refusal::unsupported_item);
        return false;
    }
    reply.header(size, 0);
    for (size_t y = 0; y < h; ++y) {
        auto* row = rgba + y * stride;
        if (!wide) {
            if (std::fwrite(row, 1, w * 4, stdout) != w * 4) return false;
            continue;
        }
        std::array<uint8_t, 4096> chunk;
        for (size_t i = 0; i < w * 4; i += chunk.size()) {
            const size_t count = std::min<uint64_t>(chunk.size(), w * 4 - i);
            for (size_t j = 0; j < count; ++j) {
                unsigned sample = row[2 * (i + j)] | (row[2 * (i + j) + 1] << 8);
                chunk[j] = (sample * 255 + 511) / 1023;
            }
            if (std::fwrite(chunk.data(), 1, count, stdout) != count) return false;
        }
    }
    return true;
}

int serve() {
    constexpr std::array<uint8_t, 15> hello{0, 0, 0, 11, 1};
    std::array<uint8_t, 15> opening;
    if (!read_exact(opening) || opening != hello) return 2;
    int pending = 0;
    if (ioctl(STDIN_FILENO, FIONREAD, &pending) == 0 && pending) return 2;
    bool confined = false;
#ifdef __linux__
    confined = prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) == 1;
#endif
    std::array<uint8_t, 25> answer{0, 0, 0, 21, 1};
    answer.back() = confined;
    if (std::fwrite(answer.data(), 1, answer.size(), stdout) != answer.size() ||
        std::fflush(stdout)) return 3;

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
