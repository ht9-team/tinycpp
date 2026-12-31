int digits(int a, int b, int c) { return 10000 * a + 100 * b + c; }

template<class... X> int pair_up(X... xs) {
    int a = 0, b = 1, c = 2;
    auto apply = [&](auto &... ys) {
        ((ys += xs), ...);
        return digits((xs + ys)...);
    };
    int first = apply(a, b, c);
    int second = apply(a, b, c);
    return first == 20508 && second == 30711 && digits(a, b, c) == 20508;
}

template<class... X> int totals(X... xs) {
    return [&](auto... ys) {
        int left = (0 + ... + (xs + sizeof...(ys)));
        int right = ((ys + sizeof...(xs)) + ... + 0);
        return left * 10 + right;
    }(4, 5);
}

struct Source {
    int value;
    template<class F> void visit(F f) { f(value); }
};

template<class... X> int visit_all(X... xs) {
    int a = 0, b = 0;
    [&](auto &... ys) {
        (xs.visit([&](auto n) { ys += n; }), ...);
    }(a, b);
    return 10 * a + b;
}

template<class... X> int matches_all(X... xs) {
    int count = 0;
    [&](auto... ys) {
        ((++count, xs == ys) && ...);
    }(1, 2, 3);
    return count;
}

template<class... X> bool empty(X... xs) {
    return [&](auto... ys) { return ((ys == xs) && ...); }();
}

int main() {
    if (!pair_up(1, 2, 3)) return 1;
    if (totals(1, 2, 3) != 135 || totals() != 9) return 2;
    if (visit_all(Source{4}, Source{2}) != 42) return 3;
    if (matches_all(1, 0, 3) != 2 || matches_all(1, 2, 3) != 3) return 4;
    return !empty();
}
