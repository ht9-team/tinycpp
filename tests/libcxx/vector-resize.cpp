#include <vector>

int live, attempts, fault;
struct Fixed {
    Fixed() { ++live; }
    Fixed(const Fixed &) = delete;
    Fixed(Fixed &&) = delete;
    ~Fixed() { --live; }
};
struct Ticket {
    int id;
    Ticket() : id(++attempts) {
        if (id == fault) throw id;
        ++live;
    }
    Ticket(const Ticket &) = delete;
    Ticket(Ticket &&other) noexcept : id(other.id) { other.id = -1; ++live; }
    ~Ticket() { --live; }
};
struct Fill {
    int value;
    explicit Fill(int n) : value(n) { ++live; }
    Fill(const Fill &other) : value(other.value) {
        if (value == fault) throw value;
        ++live;
    }
    Fill &operator=(const Fill &other) { value = other.value; return *this; }
    ~Fill() { --live; }
};

int main() {
    std::vector<int> empty(0, 42);
    empty.resize(0);
    std::vector<int> numbers(3);
    if (!empty.empty() || numbers.size() != 3 || numbers[0] || numbers[1] || numbers[2]) return 1;
    numbers[0] = 19;
    numbers[2] = 23;
    int *base = numbers.data();
    numbers.resize(1);
    numbers.resize(3);
    numbers.resize(3, 42);
    if (numbers.data() != base || numbers[0] != 19 || numbers[1] || numbers[2]) return 2;
    try { numbers.resize(~0UL); return 3; }
    catch (...) {}
    if (numbers.data() != base || numbers.size() != 3 || numbers.front() != 19) return 4;

    // The count constructor never has an existing prefix to relocate.
    { std::vector<Fixed> fixed(3); if (live != 3) return 5; }
    fault = 2;
    try { std::vector<Ticket> partial(4); return 6; }
    catch (int code) { if (code != 2 || live) return 7; }
    attempts = fault = 0;
    {
        std::vector<Ticket> tickets(2);
        tickets.resize(tickets.capacity() + 3);
        if (tickets[0].id != 1 || tickets[1].id != 2 || live != (int)tickets.size()) return 8;
        auto cap = tickets.capacity();
        Ticket *saved = tickets.data();
        tickets.resize(1);
        if (live != 1 || tickets.capacity() != cap || tickets.data() != saved) return 9;
        // Throw after one successful tail construction, in place and on growth.
        for (int i = 0; i < 2; ++i) {
            fault = attempts + 2;
            try { tickets.resize(i ? cap + 2 : 4); return 10; }
            catch (int code) { if (code != fault) return 11; }
            if (live != 1 || tickets.size() != 1 || tickets.front().id != 1 ||
                tickets.data() != saved || tickets.capacity() != cap) return 12;
        }
    }
    if (live) return 13;
    fault = 0;
    {
        Fill seed(42);
        std::vector<Fill> values(2, seed);
        seed.value = 7;
        values[1].value = 23;
        Fill *saved = values.data();
        auto cap = values.capacity();
        // The tail succeeds, then copying the second old element throws.
        fault = 23;
        try { values.resize(cap + 2, seed); return 14; }
        catch (int code) { if (code != 23) return 15; }
        if (values.size() != 2 || values.data() != saved || values.capacity() != cap ||
            live != 3 || values.front().value != 42 || values.back().value != 23) return 16;
        fault = 0;
        values.resize(cap + 2, values.front());
        if (values.size() != cap + 2 || live != (int)values.size() + 1) return 17;
        for (unsigned long i = 2; i < values.size(); ++i)
            if (values[i].value != 42) return 18;
        values.resize(1, values.back());
        if (values.size() != 1 || live != 2 || values.front().value != 42) return 19;
    }
    return live ? 20 : 0;
}
