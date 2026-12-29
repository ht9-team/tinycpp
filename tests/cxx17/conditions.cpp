int count;
int next_value() {
    ++count;
    return 4 - count;
}
int main() {
    int sum = 0;
    while (auto k = next_value()) {
        if (k == 2) continue;
        sum += k;
    }
    if (sum != 4 || count != 4) return 1;
    if (int n = sum; auto test = n - 4) return 2;
    else if (test != 0 || n != 4) return 3;
    if (int v{sum}) sum += v;
    switch (sum += 1; int k = sum) {
        case 9: sum = k; break;
        default: return 4;
    }
    if constexpr (constexpr int yes = 1) {
        goto inner;
        return 5;
        inner: sum++;
        goto done;
    }
    return 6;
done:
    return sum != 10;
}
