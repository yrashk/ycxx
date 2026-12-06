// [stmt.return], [class.copy.elision]: deducing a value result preserves implicit move.
int moves;
int moved_from_destructions;

struct Result {
    int value;
    Result(int n) : value(n) {}
    Result(const Result&) = delete;
    Result(Result&& source) : value(source.value) {
        ++moves;
        source.value = 0;
    }
    ~Result() {
        if (value == 0) ++moved_from_destructions;
    }
};

auto from_local(int n) {
    Result local(n);
    return (local);
}

decltype(auto) from_parameter(Result parameter) {
    return parameter;
}

auto from_rvalue_reference(Result&& parameter) {
    return parameter;
}

decltype(auto) from_lvalue_reference(Result& parameter) {
    return parameter;
}

int main() {
    if (from_local(19).value != 19) return 1;
    moves = 0;
    moved_from_destructions = 0;
    Result result = from_parameter(Result(23));
    if (result.value != 23 || moves != 1 || moved_from_destructions != 1) return 2;
    if (from_rvalue_reference(Result(29)).value != 29 || moves != 2) return 3;
    Result& alias = from_lvalue_reference(result);
    alias.value = 31;
    return result.value != 31;
}
