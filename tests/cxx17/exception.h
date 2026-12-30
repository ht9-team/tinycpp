#ifndef TCPP_TEST_EXCEPTION_H
#define TCPP_TEST_EXCEPTION_H
extern int events;
struct Guard {
    int id;
    Guard(int n) : id(n) {}
    ~Guard() { events = events * 10 + id; }
};
enum class Error { failed = 17 };
struct Head { int first; };
struct Detail { int code; };
struct Problem : Head, Detail {};
struct Secret : private Detail {};
struct LeftError : Detail {};
struct RightError : Detail {};
struct Ambiguous : LeftError, RightError {};
int check(bool ok);
int through_call();
void raise_case(int kind, Problem *object);
void repeat_throw();
#endif
