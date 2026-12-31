#include <type_traits>

struct Reply;
Reply fetch(int);
using Reader = Reply (*)(int);
extern Reader service;
struct Session { Reply read(int) const; };
extern Session session;
using Direct = decltype(fetch(7));
using Indirect = decltype(service(1));
using Method = decltype(session.read(0));
using Last = decltype((fetch(8)));
using Sequence = decltype((0, fetch(9)));
static_assert(std::is_same_v<Direct, Reply>);
static_assert(std::is_same_v<Indirect, Method>);
static_assert(std::is_same_v<Sequence, Last>);
struct Reply { double score; long count; };
Reply fetch(int n) { return {1.5, n}; }
Reader service = fetch;
Reply Session::read(int n) const { return service(n); }
Session session;
int main() {
    Direct a = fetch(19);
    Method b = session.read(23);
    return a.count + b.count != 42 || b.score != 1.5;
}
