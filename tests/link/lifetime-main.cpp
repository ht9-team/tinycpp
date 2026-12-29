extern "C" int puts(const char *);
int total();
struct Guard {
    Guard() { puts("open"); }
    ~Guard() { puts("close"); }
};
Guard guard;
int main(int argc, char **argv) {
    puts("main");
    if (argc != 2 || argv[1][0] != 'X' || total() != 18) return 1;
    return 37;
}
