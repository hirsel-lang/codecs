#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <span>
#include <string>
#include <sys/wait.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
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

static const Bytes hello{0,0,0,11, 1,0,0, 0,0,0,0,0,0,0,0};

class Worker {
    pid_t pid;
    int input, output, errors;

public:
    explicit Worker(char** command, bool handshake = true, const char* marker = nullptr) {
        int in[2], out[2], err[2];
        check(!pipe(in) && !pipe(out) && !pipe(err));
        pid = fork();
        check(pid >= 0);
        if (!pid) {
            if (dup2(in[0], 0) < 0 || dup2(out[1], 1) < 0 || dup2(err[1], 2) < 0) _exit(126);
            for (int fd : {in[0], in[1], out[0], out[1], err[0], err[1]}) close(fd);
            if (marker && std::string(marker) == "1") {
#ifdef __linux__
                if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) _exit(126);
#endif
            }
            execvp(command[0], command);
            _exit(127);
        }
        close(in[0]);
        close(out[1]);
        close(err[1]);
        input = in[1];
        output = out[0];
        errors = err[0];
        if (handshake) {
            send(hello);
            Bytes answer(25);
            answer[3] = 21;
            answer[4] = 1;
            answer.back() = marker && std::string(marker) == "1";
            expect(answer);
        }
    }

    void send(std::span<const uint8_t> data) {
        while (!data.empty()) {
            auto n = write(input, data.data(), data.size());
            check(n > 0);
            data = data.subspan(n);
        }
    }

    void expect(const Bytes& reply, bool pixels = false) {
        Bytes received(reply.size());
        for (size_t i = 0; i < reply.size();) {
            auto n = read(output, received.data() + i, reply.size() - i);
            check(n > 0);
            i += n;
        }
        if (!pixels && received != reply) {
            auto pos = std::mismatch(received.begin(), received.end(), reply.begin()).first;
            std::cerr << "Byte " << (pos - received.begin()) << " got " << unsigned(*pos)
                      << " expected " << unsigned(reply[pos - received.begin()]) << '\n';
            check(false);
        }
        if (pixels) for (size_t i = 0; i < reply.size(); ++i)
            check(std::abs(received[i] - reply[i]) <= (i % 4 == 3 ? 0 : 1));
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
    check(argc >= 3);
    auto command = argv + 2;
    signal(SIGPIPE, SIG_IGN);
    const std::string dir = std::string(argv[1]) + "/";
    auto file = [&](std::string name) { return read_file((dir + name).c_str()); };
    const auto image = file("ramp.heic");
    const auto reference = file("ramp.rgba");
    check(image.size() == 1999 && reference.size() == 16384);

    // Independent wire vectors at the exact visit, pixel and reply limits.
    Bytes probe{0,0,7,242, 1,2,1, 0,0,0,0,0,0,0,1,
                0,0,0,0,0,0,1,182, 0,0,0,0,0,0,16,0, 0,0,0,0,0,0,0,88};
    probe.insert(probe.end(), image.begin(), image.end());
    Bytes facts{0,0,0,88, 1,2,1, 0,0,0,0,0,0,0,1, 0, 0,0,0,0,0,0,1,182,
                      0,0,0,64, 0,0,0,64, 8,0,1, 0,0,0,0, 0,0,0,0, 0,0,0,64, 0,0,0,64, 0, 0,0,0,0};
    const std::string version = "1.0.0/libheif-1.23.7/libde265-1.1.3";
    facts.push_back(35);
    facts.insert(facts.end(), version.begin(), version.end());
    const Bytes decode{0,0,0,35, 1,2,2, 0,0,0,0,0,0,0,2,
                       0,0,0,0,0,0,6,85, 0,0,0,0,0,0,16,0, 0,0,0,0,0,0,64,20};
    Bytes pixels{0,0,64,20, 1,2,2, 0,0,0,0,0,0,0,2, 0, 0,0,0,0,0,0,6,85};

    for (auto marker : {"", "0", "1", "01", "1 ", "true"}) Worker(command, true, marker).finish(0);
    auto rejected = [&](std::span<const uint8_t> bytes) {
        Worker worker(command, false);
        worker.send(bytes);
        worker.finish(2);
    };
    for (size_t i = 0; i < hello.size(); ++i) {
        rejected(std::span(hello).first(i));
        auto wrong = hello;
        ++wrong[i];
        rejected(wrong);
    }
    rejected(probe);
    auto early = hello;
    early.insert(early.end(), probe.begin(), probe.end());
    rejected(early);

    Worker session(command);
    for (auto byte : probe) session.send({&byte, 1});
    session.expect(facts);
    auto next = decode;
    for (uint8_t id : {2, 3}) {
        next[14] = pixels[14] = id;
        session.send(next);
        session.expect(pixels);
        session.expect(reference, true);
    }
    session.finish(0);
    Worker(command).finish(0);

    auto invalid = [&](std::span<const uint8_t> bytes, bool opened = false) {
        Worker worker(command);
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
    invalid(hello);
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
        Worker worker(command);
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
    short_decode[38] = 19;
    refusal(short_decode, {0,0,0,38, 1,2,2, 0,0,0,0,0,0,0,2, 1, 0,0,0,0,0,0,0,0,
                           6,6, 0,0,0,0,0,0,64,19, 0,0,0,0,0,0,64,20}, true);
    auto damaged = probe;
    damaged[39] = 255;
    refusal(damaged, {0,0,0,21, 1,2,1, 0,0,0,0,0,0,0,1, 1, 0,0,0,0,0,0,0,8, 1});
    auto avif = probe;
    std::copy_n("avif", 4, avif.begin() + 39 + 16);
    refusal(avif, {0,0,0,21, 1,2,1, 0,0,0,0,0,0,0,1, 1, 0,0,0,0,0,0,0,20, 128});

    auto small = probe;
    small[38] = 87;
    refusal(small, {0,0,0,38, 1,2,1, 0,0,0,0,0,0,0,1, 1, 0,0,0,0,0,0,1,182,
                    6,6, 0,0,0,0,0,0,0,87, 0,0,0,0,0,0,0,88});

    auto put = [](Bytes& bytes, size_t at, uint32_t value) {
        for (int i = 3; i >= 0; --i, value >>= 8) bytes[at + i] = value & 255;
    };
    auto open = [&](const Bytes& data) {
        auto body = probe;
        body.resize(39);
        body.insert(body.end(), data.begin(), data.end());
        put(body, 0, body.size() - 4);
        put(body, 19, 100000);
        put(body, 27, 16384);
        return body;
    };
    struct Case {
        std::string name;
        uint32_t w, h, probe_visits, decode_visits;
        uint8_t depth = 8, alpha = 0, colour = 0, orientation = 1;
    };
    const Case cases[]{
        {"grid", 128,128,707,4634},
        {"alpha",64,64,677,1305,8,1},
        {"wide",64,64,435,1094,10,0,1},
        {"thumb",160,96,688,4321},
        {"turned",48,32,499,1621,8,0,0,7},
    };
    for (const auto& test : cases) {
        Worker worker(command);
        auto request = open(file(test.name + ".heic"));
        auto expected = facts;
        put(expected, 20, test.probe_visits);
        put(expected, 24, test.w);
        put(expected, 28, test.h);
        expected[32] = test.depth;
        expected[33] = test.alpha;
        expected[34] = test.orientation;
        expected[51] = test.colour;
        put(expected, 43, test.w);
        put(expected, 47, test.h);
        if (test.name == "turned") {
            put(expected, 35, 8);
            put(expected, 39, 12);
            put(expected, 43, 40);
            put(expected, 47, 60);
            auto low = request;
            put(low, 27, 4095);
            refusal(low, {0,0,0,38, 1,2,1, 0,0,0,0,0,0,0,1, 1, 0,0,0,0,0,0,1,243,
                          6,5, 0,0,0,0,0,0,15,255, 0,0,0,0,0,0,16,0});
        }
        worker.send(request);
        worker.expect(expected);
        const auto rgba = file(test.name + ".rgba");
        check(rgba.size() == 4 * test.w * test.h);
        auto read = decode;
        put(read, 19, test.decode_visits);
        put(read, 27, 16384);
        put(read, 35, 20 + rgba.size());
        worker.send(read);
        auto header = pixels;
        header[14] = 2;
        put(header, 0, 20 + rgba.size());
        put(header, 20, test.decode_visits);
        worker.expect(header);
        worker.expect(rgba, true);
        worker.finish(0);
    }
    auto unsupported = [&](Bytes data, unsigned visits, uint8_t reason) {
        Bytes answer{0,0,0,21, 1,2,1, 0,0,0,0,0,0,0,1, 1, 0,0,0,0,0,0,0,0, reason};
        put(answer, 20, visits);
        refusal(open(data), answer);
    };
    auto thumbnail = file("thumb.heic");
    check(thumbnail.at(194) == 1);
    thumbnail[194] = 2;
    unsupported(thumbnail, 688, 1);
    unsupported(file("deep.heic"), 429, 130);
    auto hdr = file("wide.heic");
    const std::string tag = "nclx";
    auto profile = std::search(hdr.begin(), hdr.end(), tag.begin(), tag.end());
    check(profile != hdr.end());
    profile[7] = 16;
    unsupported(hdr, 435, 133);
}
