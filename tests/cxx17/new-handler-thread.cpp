// Host driver only. Both accessors are supplied by a TinyCPP object.
#include <atomic>
#include <new>
#include <thread>

std::new_handler library_get() noexcept;
std::new_handler library_set(std::new_handler) noexcept;
template<int Id> void marker() {}

int main() {
    constexpr int count = 8;
    std::new_handler values[count + 1] = {
        marker<0>, marker<1>, marker<2>, marker<3>,
        marker<4>, marker<5>, marker<6>, marker<7>, nullptr
    };
    std::new_handler old[count + 1]{};
    std::atomic<int> arrived{0};
    std::atomic<bool> start{false};
    std::thread workers[count];
    if (library_get()) return 1;
    for (int i = 0; i < count; ++i) {
        workers[i] = std::thread([&, i] {
            ++arrived;
            while (!start.load()) std::this_thread::yield();
            old[i] = library_set(values[i]);
        });
    }
    while (arrived.load() != count) std::this_thread::yield();
    start = true;
    for (auto &worker : workers) worker.join();
    old[count] = library_get();
    if (library_set(nullptr) != old[count] || library_get()) return 2;
    // Every installed pointer, including the initial null, appears once
    // among the displaced values and the slot remaining after the joins.
    for (auto value : values) {
        int matches = 0;
        for (auto previous : old) if (value == previous) ++matches;
        if (matches != 1) return 3;
    }
}
