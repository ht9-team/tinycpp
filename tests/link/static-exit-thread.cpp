#ifdef STATIC_EXIT_ENTRY
// Compile this half twice with TinyCPP. Only the host driver uses threads.
extern "C" int puts(const char *);
extern "C" int initialize_shared() noexcept;
extern "C" void finished(int) noexcept;

struct SharedExit {
    int value;
    SharedExit() noexcept : value(initialize_shared()) {}
    ~SharedExit() { puts(value == 42 ? "thread exit" : "bad shared value"); }
};
inline int *shared_address() {
    static SharedExit instance;
    return &instance.value;
}
struct Lane {
    int id;
    Lane(int n) noexcept : id(n) {}
    ~Lane() { finished(id); }
};
template<int N> int *lane() {
    static Lane item(N);
    return &item.id;
}
extern "C" int *STATIC_EXIT_ENTRY(int id) {
    switch (id) {
        case 0: return lane<0>();
        case 1: return lane<1>();
        case 2: return lane<2>();
        case 3: return lane<3>();
        case 4: return lane<4>();
        case 5: return lane<5>();
        case 6: return lane<6>();
        case 7: return lane<7>();
        default: return shared_address();
    }
}
#else
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

extern "C" int *exit_left(int);
extern "C" int *exit_right(int);
static std::atomic<int> builds{0};
extern "C" int initialize_shared() noexcept {
    ++builds;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    return 42;
}
extern "C" void finished(int id) noexcept {
    static unsigned seen;
    if (id < 0 || id >= 8 || (seen & (1u << id))) std::abort();
    seen |= 1u << id;
    if (seen == 255) std::puts("eight lanes released");
}

int main() {
    std::atomic<int> ready{0};
    std::atomic<int> registered{0};
    std::thread workers[16];
    int *values[16]{};
    int *lanes[16]{};
    for (int i = 0; i < 16; ++i) {
        workers[i] = std::thread([&, i] {
            ++ready;
            while (ready != 16) std::this_thread::yield();
            auto entry = i % 2 ? exit_left : exit_right;
            int *p = entry(-1);
            if (*p == 42) values[i] = p;
            ++registered;
            while (registered != 16) std::this_thread::yield();
            lanes[i] = entry(i/2);
        });
    }
    for (auto &worker : workers) worker.join();
    if (builds != 1 || !values[0]) return 1;
    for (int *p : values) if (p != values[0]) return 2;
    for (int i = 0; i < 16; i += 2)
        if (!lanes[i] || lanes[i] != lanes[i+1] || *lanes[i] != i/2) return 3;
    std::puts("joined");
}
#endif
