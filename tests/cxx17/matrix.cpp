int first(const int (&row)[3]);
int total(const int rows[][3], unsigned count);
int update(int (&row)[3], int value);
int at(int (*matrix)[3], int i, int j);
template<class T> int bytes(T &v) { return sizeof(v); }
int matrix[][3] = {1, 2, 3, 4, 5, 6};
char strings[][5] = {"abc", "de", "f"};
struct Cube { int values[2][2][2]; };
static_assert(sizeof(matrix) == 24 && sizeof(int[2][3]) == 24);
static_assert(sizeof(strings) == 15);
int main() {
    constexpr int start[] = {42, 1, 0};
    if (first(start) != 42 || first(matrix[1]) != 4) return 7;
    int (*p)[3] = matrix;
    int (&row)[3] = p[1];
    if (total(matrix, 2) != 21 || update(row, 27) != 6) return 1;
    if (at(p, 1, 2) != 27 || total(matrix, 2) != 42) return 2;
    if (bytes(matrix) != 24 || bytes(row) != 12 || bytes(strings) != 15) return 3;
    if (strings[1][1] != 'e' || strings[2][4]) return 4;
    int local[][3] = {{1, 2}, {3}, {4, 5, 6}};
    static_assert(sizeof(local) == 36);
    int sum = 0;
    for (auto &r : local)
        for (int v : r) sum += v;
    if (sum != 21 || local[0][2] || local[1][2]) return 5;
    Cube cube = {1,2,3,4,5,6,7,8};
    if (cube.values[1][0][1] != 6 || cube.values[0][1][1] != 4) return 6;
    int flat[][2] = {1,2,3};
    return sizeof(flat) != 16 || flat[1][0] != 3 || flat[1][1] != 0;
}
