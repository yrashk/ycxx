// [dcl.fct] Array parameters adjust to pointers in C++ as well.
int second(const int values[2]);

int second(const int *values) {
    return values[1];
}

int main() {
    int values[2] = {11, 23};
    return second(values) != 23;
}
