#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <span>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

using Bytes = std::vector<uint8_t>;

static void check(bool passed, int line = __builtin_LINE()) {
    if (!passed) {
        std::cerr << "Frame check failed at line " << line << '\n';
        std::exit(1);
    }
}

static Bytes read_file(const char* path) {
    std::ifstream file(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(file), {});
}

class Worker {
    pid_t pid;
    int input, output, errors;

public:
    explicit Worker(const char* program) {
        int in[2], out[2], err[2];
        check(!pipe(in) && !pipe(out) && !pipe(err));
        pid = fork();
        check(pid >= 0);
        if (!pid) {
            if (dup2(in[0], 0) < 0 || dup2(out[1], 1) < 0 || dup2(err[1], 2) < 0) _exit(126);
            for (int fd : {in[0], in[1], out[0], out[1], err[0], err[1]}) close(fd);
            execl(program, program, nullptr);
            _exit(127);
        }
        close(in[0]);
        close(out[1]);
        close(err[1]);
        input = in[1];
        output = out[0];
        errors = err[0];
    }

    void send(std::span<const uint8_t> data) {
        while (!data.empty()) {
            auto n = write(input, data.data(), data.size());
            check(n > 0);
            data = data.subspan(n);
        }
    }

    void expect(const Bytes& reply) {
        Bytes received(reply.size());
        for (size_t i = 0; i < reply.size();) {
            auto n = read(output, received.data() + i, reply.size() - i);
            check(n > 0);
            i += n;
        }
        check(received == reply);
    }

    void finish(int expected) {
        close(input);
        uint8_t extra;
        check(read(output, &extra, 1) == 0 && read(errors, &extra, 1) == 0);
        close(output);
        close(errors);
        int status;
        check(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == expected);
    }
};

int main(int argc, char** argv) {
    check(argc == 4);
    signal(SIGPIPE, SIG_IGN);
    const auto image = read_file(argv[2]);
    const auto reference = read_file(argv[3]);
    check(image.size() == 1999 && reference.size() == 6144);

    // Independent wire vectors at the exact visit, pixel and reply limits.
    Bytes probe{0,0,7,242, 1,2,1, 0,0,0,0,0,0,0,1,
                0,0,0,0,0,0,1,182, 0,0,0,0,0,0,16,0, 0,0,0,0,0,0,0,38};
    probe.insert(probe.end(), image.begin(), image.end());
    const Bytes facts{0,0,0,30, 1,2,1, 0,0,0,0,0,0,0,1, 0, 0,0,0,0,0,0,1,182,
                      0,0,0,64, 0,0,0,64, 8,0};
    const Bytes decode{0,0,0,35, 1,2,2, 0,0,0,0,0,0,0,2,
                       0,0,0,0,0,0,6,85, 0,0,0,0,0,0,16,0, 0,0,0,0,0,0,24,30};
    Bytes pixels{0,0,24,30, 1,2,2, 0,0,0,0,0,0,0,2, 0, 0,0,0,0,0,0,6,85,
                 0,0,0,64, 0,0,0,64, 8,0};
    pixels.insert(pixels.end(), reference.begin(), reference.end());

    Worker session(argv[1]);
    for (auto byte : probe) session.send({&byte, 1});
    session.expect(facts);
    auto next = decode;
    for (uint8_t id : {2, 3}) {
        next[14] = pixels[14] = id;
        session.send(next);
        session.expect(pixels);
    }
    session.finish(0);
    Worker(argv[1]).finish(0);

    auto invalid = [&](std::span<const uint8_t> bytes, bool opened = false) {
        Worker worker(argv[1]);
        if (opened) {
            worker.send(probe);
            worker.expect(facts);
        }
        worker.send(bytes);
        worker.finish(2);
    };
    for (size_t n = 1; n < decode.size(); ++n) {
        invalid(std::span(probe).first(n));
        invalid(std::span(decode).first(n), true);
    }
    invalid(std::span(probe).first(39));
    invalid(std::span(probe).first(probe.size() - 1));
    invalid(decode);
    invalid(probe, true);
    invalid(Bytes{0,0,0,0});
    invalid(Bytes{4,0,0,36});
    invalid(Bytes{255,255,255,255});
    auto pipeline = probe;
    pipeline.insert(pipeline.end(), decode.begin(), decode.end());
    invalid(pipeline);
    for (auto [offset, value] : {std::pair{4,2}, {5,1}, {6,0}, {6,2}, {7,1}, {14,0}, {14,2}, {38,37}}) {
        auto wrong = probe;
        wrong[offset] = value;
        invalid(wrong);
    }
    for (auto [offset, value] : {std::pair{3,34}, {3,36}, {4,0}, {5,1}, {6,1}, {6,3}, {14,1}, {14,3}}) {
        auto wrong = decode;
        wrong[offset] = value;
        invalid(wrong, true);
    }
    auto refusal = [&](Bytes request, const Bytes& answer, bool opened = false) {
        Worker worker(argv[1]);
        if (opened) {
            worker.send(probe);
            worker.expect(facts);
        }
        worker.send(request);
        worker.expect(answer);
        worker.finish(0);
    };
    auto short_read = probe;
    short_read[22] = 181;
    refusal(short_read, {0,0,0,38, 1,2,1, 0,0,0,0,0,0,0,1, 1, 0,0,0,0,0,0,1,178,
                         6,3, 0,0,0,0,0,0,1,181, 0,0,0,0,0,0,1,182});
    auto short_decode = decode;
    short_decode[22] = 84;
    refusal(short_decode, {0,0,0,38, 1,2,2, 0,0,0,0,0,0,0,2, 1, 0,0,0,0,0,0,0,0,
                           6,3, 0,0,0,0,0,0,6,84, 0,0,0,0,0,0,6,85}, true);
    short_decode = decode;
    short_decode[29] = 15;
    short_decode[30] = 255;
    refusal(short_decode, {0,0,0,38, 1,2,2, 0,0,0,0,0,0,0,2, 1, 0,0,0,0,0,0,0,0,
                           6,5, 0,0,0,0,0,0,15,255, 0,0,0,0,0,0,16,0}, true);
    short_decode = decode;
    short_decode[38] = 29;
    refusal(short_decode, {0,0,0,38, 1,2,2, 0,0,0,0,0,0,0,2, 1, 0,0,0,0,0,0,0,0,
                           6,6, 0,0,0,0,0,0,24,29, 0,0,0,0,0,0,24,30}, true);
    auto damaged = probe;
    damaged[39] = 255;
    refusal(damaged, {0,0,0,21, 1,2,1, 0,0,0,0,0,0,0,1, 1, 0,0,0,0,0,0,0,8, 1});
    auto avif = probe;
    std::copy_n("avif", 4, avif.begin() + 39 + 16);
    refusal(avif, {0,0,0,21, 1,2,1, 0,0,0,0,0,0,0,1, 1, 0,0,0,0,0,0,0,20, 128});
}
