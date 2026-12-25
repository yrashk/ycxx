// N3096 §§6.7.6.3, 6.8.6.4p3. Forward an interior pointer through a call.
typedef const char *Text;
Text identity(const char *p);

const char *identity(const char *p) {
    return p;
}

Text forward(char *p) {
    return identity(p);
}

int main(void) {
    char data[3] = {10, 20, 30};
    const char *p = forward(&data[1]);
    if (p != &data[1]) return 1;
    data[1] = 42;
    if (*p != 42) return 2;
    return 0;
}
