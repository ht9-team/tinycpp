// Host-only driver for two separately compiled TinyCPP objects.
#include <atomic>
#include <thread>
#include <vector>
#include <chrono>

int *array_left();
int *array_right();
int *from_left();
int *from_right();
int *record_left();
int *record_right();
std::atomic<int> builds{0};
int build_shared() {
    ++builds;
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    return 40;
}
std::atomic<int> calls{0};
int initialize_once() {
    ++calls;
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    return 42;
}

int main() {
    std::atomic<int> ready{0};
    std::atomic<bool> go{false};
    int *results[16]{};
    int *records[16]{};
    std::vector<std::thread> threads;
    for (int i = 0; i < 16; ++i) {
        threads.emplace_back([&, i] {
            ++ready;
            while (!go.load()) std::this_thread::yield();
            int *p = i % 2 ? from_left() : from_right();
            if (*p == 42) results[i] = p;
            records[i] = i % 2 ? record_left() : record_right();
        });
    }
    while (ready != 16) std::this_thread::yield();
    go = true;
    for (auto &t : threads) t.join();
    if (calls != 1 || !results[0]) return 1;
    for (int *p : results) if (p != results[0]) return 2;
    if (builds != 1 || !records[0]) return 3;
    for (int *p : records) if (p != records[0]) return 4;
    if (array_left() != array_right() || array_left()[0] + array_right()[1] != 42) return 5;
    ++array_left()[0];
    if (array_right()[0] != 20) return 6;
    return from_left() != from_right() || calls != 1;
}
