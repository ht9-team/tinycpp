#include "jobs.h"
#include <iostream>
#include <utility>

int main() {
    JobQueue queue;
    Job *first = nullptr;
    for (int id = 1; id <= 6; ++id) {
        auto job = std::make_unique<Job>(id, 2 * id);
        if (id == 1) first = job.get();
        queue.submit(std::move(job));
        if (job) return 1;
    }
    if (Job::live != 6 || queue.pending_units() != 42) return 2;

    int done = 0;
    int units = 0;
    for (;;) {
        auto job = queue.take();
        if (!job) break;
        if (job->id != done + 1 || (done == 0 && job.get() != first)) return 3;
        ++done;
        units += job->units;
        if (queue.pending_units() != 42 - units) return 4;
    }
    if (done != 6 || units != 42 || Job::live != 0) return 5;
    std::cout << done << " jobs, " << units << " units\n";
    return std::cout.fail() ? 6 : 0;
}
