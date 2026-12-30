template<int R, int C> struct Shape {};
template<int R> struct Row {
    int width;
    template<int C> Row(Shape<R, C>) : width(C) {}
    int area() const { return R * width; }
};
template<int R, int C> struct Grid {
    int total;
    Grid(Shape<C, R>) : total(R * 10 + C) {}
};
template<int R, int C> int area(Shape<R, C>) { return R * C; }
template<int R> int diagonal(Shape<R, R>) { return R; }
template<int N> int axis(Shape<N, 1>) { return N; }
template<int N> int axis(Shape<1, N>) { return -N; }

Shape<6, 7> dims;
Row global(dims);
int main() {
    Row<6> *r = &global;
    if (r->width != 7 || r->area() != 42 || area(dims) != 42) return 1;
    Shape<6, 3> shorter;
    Row other{shorter};
    if (other.area() != 18 || Row(dims).area() != 42) return 2;
    Grid grid(dims);
    Grid<7, 6> *g = &grid;
    if (g->total != 76) return 3;
    Shape<4, 4> square;
    Shape<3, 1> col;
    Shape<1, 3> line;
    return diagonal(square) != 4 || axis(col) != 3 || axis(line) != -3;
}
