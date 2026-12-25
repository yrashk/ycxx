// [basic.start.dynamic]. A prior writable object can supply the value in C++.
int input = 3;
int values[] = {1 + 2, input * 2};

int main() {
    return values[0] != 3 || values[1] != 6;
}
