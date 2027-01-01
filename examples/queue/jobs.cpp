#include "jobs.h"
#include <utility>

int Job::live = 0;
Job::Job(int number, int work) : id(number), units(work) { ++live; }
Job::~Job() { --live; }

void JobQueue::submit(std::unique_ptr<Job> job) {
    if (job) jobs.push_back(std::move(job));
}

std::unique_ptr<Job> JobQueue::take() {
    if (jobs.empty()) return std::unique_ptr<Job>();
    // Leave empty slots in place until the batch is drained.
    auto job = std::move(jobs[head]);
    if (++head == jobs.size()) {
        jobs.clear();
        head = 0;
    }
    return job;
}

int JobQueue::pending_units() const {
    int units = 0;
    for (const auto &job : jobs)
        if (job) units += job->units;
    return units;
}
