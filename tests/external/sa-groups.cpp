#include <atcoder/string>
#include <cstdio>
#include <string>

// Compare suffixes of the original byte array directly. No sorting or
// library string operations participate in the reference calculation.
int prefix(const char *bytes, int n, int a, int b) {
    int k = 0;
    while (a + k < n && b + k < n && bytes[a + k] == bytes[b + k]) ++k;
    return k;
}

int check(const char *bytes, int n) {
    std::string text(bytes, n);
    auto sa = atcoder::suffix_array(text);
    auto z = atcoder::z_algorithm(text);
    if ((int)sa.size() != n || (int)z.size() != n) return 1;
    // Count strictly smaller suffixes to obtain each suffix's absolute rank.
    for (int i = 0; i < n; ++i) {
        int rank = 0;
        for (int j = 0; j < n; ++j) {
            if (i == j) continue;
            int k = prefix(bytes, n, i, j);
            if (j + k == n || (i + k < n && bytes[j + k] < bytes[i + k])) ++rank;
        }
        if (sa[rank] != i) return 2;
        if (z[i] != prefix(bytes, n, 0, i)) return 3;
    }
    // ACL requires a nonempty input for lcp_array. Every offset in sa has
    // already been checked against the independently computed ranks.
    if (!n) return 0;
    auto lcp = atcoder::lcp_array(text, sa);
    if ((int)lcp.size() != n - 1) return 4;
    for (int i = 1; i < n; ++i)
        if (lcp[i - 1] != prefix(bytes, n, sa[i - 1], sa[i])) return 5;
    return 0;
}

int main() {
    // Exercise the special cases and both sides of the naive / doubling /
    // SA-IS thresholds, including periodic data and embedded zero bytes.
    const int lengths[] = {0, 1, 2, 9, 10, 39, 40, 41, 97};
    char bytes[97] = {};
    int count = 0;
    for (int n : lengths) {
        for (int pattern = 0; pattern < 4; ++pattern) {
            for (int i = 0; i < n; ++i) {
                if (pattern == 0) bytes[i] = 'a';
                else if (pattern == 1) bytes[i] = (i % 2) ? 'a' : 'b';
                else if (pattern == 2) bytes[i] = 'a' + (i * i + 7 * i + i / 3) % 11;
                else bytes[i] = (i % 5) ? 'z' - i % 7 : '\0';
            }
            int status = check(bytes, n);
            if (status) {
                std::printf("failed length %d pattern %d check %d\n", n, pattern, status);
                return status;
            }
            ++count;
        }
    }
    std::printf("%d suffix and prefix checks\n", count);
    return 0;
}
