#include <algorithm>
#include <deque>
#include <functional>
#include <memory>
#include <queue>
#include <utility>
#include <vector>

int alive, until_throw;
struct Job {
    int n;
    explicit Job(int v) : n(v) {
        if (v < 0) throw v;
        ++alive;
    }
    Job(const Job &other) : n(other.n) {
        if (until_throw && !--until_throw) throw 7;
        ++alive;
    }
    ~Job() { --alive; }
};
struct Task { int rank, id; };
struct Earlier {
    bool operator()(const Task &a, const Task &b) const {
        if (a.rank != b.rank) return a.rank > b.rank;
        return a.id > b.id;
    }
};
int main() {
    {
        std::deque<Job> d;
        for (int i = 0; i < 4; ++i) d.emplace_back(i);
        d.pop_front();
        d.pop_front();
        Job *keep = &d.front();
        for (int i = 4; i < 70; ++i) d.emplace_back(i);
        for (int i = 1; i >= -60; --i) d.emplace_front(100 - i);
        if (d.size() != 130 || &d[62] != keep || d.front().n != 160 || d.back().n != 69) return 1;
        d.push_front(d.back());
        d.push_back(d.front());
        if (d.front().n != 69 || d.back().n != 69 || alive != 132) return 2;
        d.pop_front();
        d.pop_back();
        try { d.emplace_front(-2); return 3; } catch (int e) { if (e != -2) return 4; }
        if (alive != 130 || d.front().n != 160) return 5;
        until_throw = 3;
        try { std::deque<Job> copy(d); return 6; } catch (int e) { if (e != 7) return 7; }
        if (alive != 130) return 8;
        std::deque<Job> copy(d);
        copy[62].n = 42;
        if (d[62].n != 2 || alive != 260) return 9;
        std::deque<Job> moved(std::move(copy));
        d.clear();
        if (alive != 130 || moved[62].n != 42) return 10;
    }
    if (alive) return 11;
    std::queue<std::unique_ptr<int>> q;
    q.emplace(new int(40));
    q.push(std::make_unique<int>(2));
    if (q.size() != 2 || *q.front() + *q.back() != 42) return 12;
    q.pop();
    if (*q.front() != 2) return 13;
    q.pop();
    if (!q.empty()) return 14;
    std::priority_queue<int> high;
    std::priority_queue<int, std::vector<int>, std::greater<int>> low;
    for (int i = 0; i < 101; ++i) {
        high.push((i * 37) % 101);
        low.emplace((i * 37) % 101);
    }
    for (int i = 0; i < 101; ++i) {
        if (low.top() != i || high.top() != 100 - i) return 15;
        low.pop();
        high.pop();
    }
    if (!high.empty() || !low.empty()) return 16;
    std::priority_queue<Task, std::vector<Task>, Earlier> jobs;
    jobs.push({3, 9}); jobs.push({1, 5}); jobs.push({1, 2});
    if (jobs.top().id != 2) return 17;
    jobs.pop();
    if (jobs.top().id != 5) return 18;
    int data[] = {4, 2, 3, 1, 5};
    std::make_heap(data, data + 4);
    if (data[0] != 4) return 19;
    std::push_heap(data, data + 5);
    if (data[0] != 5) return 20;
    std::pop_heap(data, data + 5);
    std::sort_heap(data, data + 4);
    for (int i = 0; i < 5; ++i) if (data[i] != i + 1) return 21;
    return 0;
}
