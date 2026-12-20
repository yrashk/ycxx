// [dcl.link] and [stmt.return]. Both C++ paths return an explicit result.
extern "C" int update(int *p, int stop) {
    *p += 3;
    if (stop) return *p;
    *p *= 2;
    return *p;
}

int main() {
    int value = 1;
    update(&value, 0);
    if (value != 8) return 1;
    return update(&value, 1) != 11;
}
