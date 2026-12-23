#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#ifdef __APPLE__
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/event.h>
#else
#include <sys/inotify.h>
#endif
#include <sys/resource.h>
#include <unistd.h>

namespace {
constexpr std::string_view build = "1.0.0/libheif-1.23.7/libde265-1.1.3";
constexpr char marker[] = "worker.pid";

void put(unsigned value, unsigned count) {
    while (count) std::putchar((value >> (8 * --count)) & 255);
}

void header(unsigned size, unsigned op, unsigned id) {
    put(size, 4);
    put(1, 1);
    put(2, 1);
    put(op, 1);
    put(0, 4);
    put(id, 4);
    put(0, 1);
    put(0, 4);
    put(1, 4);
}

int observe(int command) {
    if (command == '?') {
#ifdef __APPLE__
        int dir = open(".", O_EVTONLY);
        int fd = kqueue();
        struct kevent event;
        EV_SET(&event, dir, EVFILT_VNODE, EV_ADD | EV_CLEAR, NOTE_WRITE, 0, nullptr);
        if (dir < 0 || fd < 0 || kevent(fd, &event, 1, nullptr, 0, nullptr) < 0) return 5;
        while (access(marker, F_OK)) {
            if (kevent(fd, nullptr, 0, &event, 1, nullptr) != 1) return 6;
        }
        close(dir);
#else
        int fd = inotify_init1(IN_CLOEXEC);
        if (fd < 0 || inotify_add_watch(fd, ".", IN_MOVED_TO) < 0) return 5;
        char event[4096];
        if (access(marker, F_OK) && read(fd, event, sizeof(event)) <= 0) return 6;
#endif
        close(fd);
    }
    int pid = 0;
    char tag = 0;
    if (!(std::ifstream(marker) >> pid >> tag)) return command == '-' ? 0 : 1;
#ifdef __APPLE__
    const bool alive = pid > 0 && (kill(pid, 0) == 0 || errno != ESRCH);
#else
    const bool alive = access(("/proc/" + std::to_string(pid)).c_str(), F_OK) == 0;
#endif
    if (command == '?') return alive && tag == 'c' ? 0 : 2;
    if (alive || command != tag) return 3;
    return std::remove(marker) == 0 ? 0 : 4;
}
}

int main() {
    const auto first = std::getchar();
    if (first != 0) return observe(first);
    std::array<unsigned char, 39> probe{};
    if (std::fread(probe.data(), 1, probe.size(), stdin) != probe.size() ||
        probe[2] != 36 || probe[5] != 1 || probe[13] != 1) return 10;
    const char tag = probe.back();
    if (access(marker, F_OK) == 0) return 11;
    std::ofstream("starting") << getpid() << ' ' << tag;
    if (std::rename("starting", marker)) return 17;
    switch (tag) {
    case 'c':
    case 'h': pause(); return 12;
    case 'x': {
        const rlimit none{};
        setrlimit(RLIMIT_CORE, &none);
        std::abort();
    }
    case 'e': return 0;
    case 's': put(88, 4); put(1, 1); return 0;
    case 'l': put(0xffffffff, 4); std::fflush(stdout); pause(); return 13;
    case 'f':
        for (int i = 0; i < 1024; ++i) {
            char chunk[4096]{};
            std::fwrite(chunk, 1, sizeof(chunk), stderr);
        }
        break;
    }
    header(88, 1, tag == 'i' ? 2 : 1);
    put(1, 4); put(1, 4);
    put(8, 1); put(0, 1); put(1, 1);
    put(0, 4); put(0, 4); put(1, 4); put(1, 4);
    put(0, 1); put(0, 4);
    put(build.size(), 1);
    std::putchar(tag == 'v' ? '2' : '1');
    std::fwrite(build.data() + 1, 1, build.size() - 1, stdout);
    std::fflush(stdout);
    if (tag == 'i' || tag == 'v') return std::getchar() == EOF ? 0 : 14;
    std::array<unsigned char, 39> decode{};
    if (std::fread(decode.data(), 1, decode.size(), stdin) != decode.size() ||
        decode[3] != 35 || decode[6] != 2 || decode[14] != 2) return 15;
    header(tag == 'p' ? 23 : tag == 'b' ? 25 : 24, 2, tag == 'n' ? 1 : 2);
    put(0x102030, 3);
    if (tag != 'p') put(255, 1);
    if (tag == 'b') put(1, 1);
    std::fflush(stdout);
    if (std::getchar() != EOF) return 16;
    return tag == 'z' ? 9 : 0;
}
