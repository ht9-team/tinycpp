#pragma once

extern int plain_in, plain_out, aligned_in, aligned_out, member_out, errors;
extern int trace, fail_destruction;
extern void *complete;

// Only this secondary base is visible at the delete-expression.
struct View {
    virtual ~View() noexcept(false) { trace = trace * 10 + 2; }
    void operator delete(void *) noexcept { ++member_out; }
};
View *acquire(bool wide);
