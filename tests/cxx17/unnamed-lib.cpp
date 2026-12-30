namespace {
int count = 21;
int data[2] = {11, 11};
auto [first, second] = data;
int read() { return ++count; }
}
int other() { return read() + first - second; }
