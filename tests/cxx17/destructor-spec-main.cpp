#include "destructor-spec.h"
#include <type_traits>

static_assert(std::is_destructible_v<RiskBox>);
static_assert(!std::is_nothrow_destructible_v<Defaulted>);
static_assert(!std::is_nothrow_destructible_v<Join>);
static_assert(std::is_nothrow_destructible_v<Strict>);
static_assert(!std::is_trivially_destructible_v<Quiet>);
static_assert(std::is_trivially_destructible_v<Risk &>);

struct SafeMember { Quiet part; };
void isolated_query(SafeMember &member) {
    Risk enclosing;
    static_assert(noexcept(member.~SafeMember()));
    static_assert(noexcept(Quiet()));
    static_assert(!noexcept(Risk()));
}

// Use lvalue receivers so construction cannot affect the noexcept queries.
void member_specs(Quiet &quiet, Nested &nested, Early &early, Outside &outside,
                  Defaulted &array, LateDefault &late, FromBase &base, References &refs) {
    static_assert(noexcept(quiet.~Quiet()));
    static_assert(!noexcept(nested.~Nested()));
    static_assert(!noexcept(early.~Early()));
    static_assert(!noexcept(outside.~Outside()));
    static_assert(!noexcept(array.~Defaulted()));
    static_assert(!noexcept(late.~LateDefault()));
    static_assert(!noexcept(base.~FromBase()));
    static_assert(noexcept(refs.~References()));
}
void explicit_specs(Strict &strict, Relaxed &relaxed, QuietBox &quiet, RiskBox &risk) {
    static_assert(noexcept(strict.~Strict()));
    static_assert(!noexcept(relaxed.~Relaxed()));
    static_assert(noexcept(quiet.~QuietBox()));
    static_assert(!noexcept(risk.~RiskBox()));
}
void virtual_specs(VirtualRoot &root, VirtualChild &child, Narrow &narrow,
                   DirectVirtual &direct, Left &left, Right &right, Join &join) {
    static_assert(!noexcept(root.~VirtualRoot()));
    static_assert(!noexcept(child.~VirtualChild()));
    static_assert(noexcept(narrow.~Narrow()));
    static_assert(!noexcept(direct.~DirectVirtual()));
    static_assert(noexcept(left.~Left()) && noexcept(right.~Right()));
    static_assert(!noexcept(join.~Join()));
}

struct Guard { ~Guard() { note(9); } };
static bool check(Scenario which, int fault, unsigned long order) {
    events = 0;
    throw_at = fault;
    int caught = 0;
    try {
        Guard caller;
        // Here the call sites see only the destructor declarations.
        if (which == OutOfLine) {
            Outside object;
        } else if (which == Late) {
            LateDefault object;
        } else if (which == VirtualDelete) {
            delete make_child();
        } else {
            exercise(which);
        }
    } catch (int code) {
        caught = code;
    } catch (...) {
        return false;
    }
    return !throw_at && events == order && caught == (fault ? 100 + fault : 0);
}

int main() {
    if (!check(Implicit, 2, 219)) return 1;
    if (!check(InClass, 4, 4219)) return 2;
    if (!check(InClass, 2, 4219)) return 3;
    if (!check(OutOfLine, 3, 3219)) return 4;
    if (!check(OutOfLine, 2, 3219)) return 5;
    if (!check(ArrayMember, 3, 3219)) return 6;
    if (!check(Late, 2, 29)) return 7;
    if (!check(Base, 2, 6129)) return 8;
    if (!check(Specialization, 2, 529)) return 9;
    if (!check(VirtualDelete, 2, 1729)) return 10;
    if (!check(SharedBase, 2, 68729)) return 11;
    if (!check(ExplicitSafe, 0, 529)) return 12;
    if (!check(ExplicitThrow, 8, 819)) return 13;
    return 0;
}
