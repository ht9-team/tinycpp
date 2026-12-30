enum class State : int { ready = 5 };
enum Result : int { success = 3 };

template<class T> constexpr int extent() {
    enum class Size : T { start = 1, end = start + 2 };
    using S = Size;
    return sizeof(S) + static_cast<int>(S::end);
}
static_assert(extent<short>() == 5 && extent<unsigned char>() == 4);

namespace wire {
enum class Code { value = 9 };
int decode() {
    enum class Code : short { value = 42 };
    return static_cast<int>(Code::value);
}
}

int main() {
    if (wire::decode() != 42 || static_cast<int>(wire::Code::value) != 9) return 1;
    State outer = State::ready;
    {
        enum class State : unsigned char;
        constexpr State initial{40};
        enum struct State : unsigned char { ready = 40, next = ready + 2 };
        static_assert(sizeof(State) == 1 && initial == State::ready);
        enum State local = State::next;
        State *p = new State;
        *p = local;
        int code = static_cast<int>(*p);
        delete p;
        if (code != 42) return 2;
        {
            enum class State { ready = -1 };
            if (static_cast<int>(State::ready) != -1) return 3;
        }
        if (local != State::next || initial != State::ready) return 4;
    }
    {
        enum class State : bool { ready = true };
        if (!static_cast<bool>(State::ready)) return 5;
    }
    {
        enum Result : short { success = 8, more = success + 2 };
        if (success != 8 || more != 10 || more != Result::more) return 6;
        {
            enum Result : int { success = 5, more = success + 1 };
            if (success != 5 || more != 6) return 7;
        }
        if (success != 8 || more != 10) return 8;
    }
    if (success != 3 || outer != State::ready) return 9;
    return 0;
}
