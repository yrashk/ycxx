extern "C" int adjust(int);
typedef signed int Sample;
typedef const Sample Fixed;
typedef Fixed Reading;

static Sample expected(Reading value) {
    return value + 7;
}

int main() {
    if (adjust(-19) != expected(-19))
        return 1;
    if (adjust(0) != expected(0))
        return 2;
    return 0;
}
