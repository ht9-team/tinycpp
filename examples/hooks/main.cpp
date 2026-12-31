int price(int);
int main() {
#ifdef CUSTOM_HOOKS
    return price(20) != 42;
#else
    return price(20) != 20;
#endif
}
