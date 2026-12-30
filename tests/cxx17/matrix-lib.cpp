int first(const int (&row)[3]) {
    return row[0];
}
int total(const int (*rows)[3], unsigned count) {
    int result = 0;
    for (unsigned i = 0; i < count; ++i)
        for (int j = 0; j < 3; ++j) result += rows[i][j];
    return result;
}
int update(int (&row)[3], int value) {
    int old = row[2];
    row[2] = value;
    return old;
}
int at(int matrix[2][3], int i, int j) {
    return matrix[i][j];
}
