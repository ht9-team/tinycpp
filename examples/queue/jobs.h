#pragma once
#include <cstddef>
#include <memory>
#include <vector>

struct Job {
    int id;
    int units;
    static int live;

    Job(int number, int work);
    Job(const Job &) = delete;
    Job &operator=(const Job &) = delete;
    ~Job();
};

class JobQueue {
    std::vector<std::unique_ptr<Job>> jobs;
    std::size_t head = 0;
public:
    void submit(std::unique_ptr<Job> job);
    std::unique_ptr<Job> take();
    int pending_units() const;
};
