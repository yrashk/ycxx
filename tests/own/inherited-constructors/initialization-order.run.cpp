// [class.inhctor.init] The inherited constructor's argument is evaluated before the derived
// object's initialization. The base is initialized before the derived member.
int trace;

int record(int digit) {
    trace = trace * 10 + digit;
    return digit;
}

struct Base {
    int base;
    explicit Base(int digit) : base(record(digit)) {}
};

struct Derived : Base {
    using Base::Base;
    int member = record(3);
};

int main() {
    Derived object(record(1) + 1);
    return object.base == 2 && object.member == 3 && trace == 123 ? 0 : 1;
}
