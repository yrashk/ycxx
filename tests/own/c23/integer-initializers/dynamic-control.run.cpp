// [basic.start.dynamic] A C++ initializer can call a non-constexpr function.
int next_value() {
    return 29;
}

const int value = next_value();

int main() {
    return value != 29;
}
