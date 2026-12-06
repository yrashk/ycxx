// [basic.scope.scope] Each automatic declaration runs its initializer.
int trace;

int record(int digit) {
    trace = trace * 10 + digit;
    return digit;
}

int main() {
    int _ = record(2);
    int first = _;
    auto _ = record(3);
    {
        int _ = record(4);
        if (_ != 4)
            return 1;
    }
    return first == 2 && trace == 234 ? 0 : 2;
}
