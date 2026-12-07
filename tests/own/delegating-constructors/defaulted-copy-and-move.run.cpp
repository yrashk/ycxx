struct Fields {
    int value;
    char day;
};

struct Calendar {
    Fields fields;

    constexpr Calendar(short input) : fields{input, 5} {}

    static constexpr Calendar from_days(int input, int& evaluations) {
        ++evaluations;
        return Calendar(short(input));
    }

    constexpr Calendar(int input, int& evaluations) : Calendar(from_days(input, evaluations)) {
        ++fields.value;
    }
};

struct Derived : Calendar {
    char other;
    constexpr Derived(int input, int& evaluations) : Calendar(input, evaluations), other(7) {}
};

struct Explicit {
    int value;
    constexpr Explicit(short value) : value(value) {}
    constexpr Explicit(Explicit&&) = default;
    static constexpr Explicit from_value(int value) { return Explicit(short(value)); }
    constexpr Explicit(int value) : Explicit(from_value(value)) {}
};

struct Copy {
    int value;
    constexpr Copy(short value) : value(value) {}
    constexpr Copy(const Copy&) = default;
    constexpr Copy(const Copy& source, int add) : Copy(source) { value += add; }
};

constexpr bool check() {
    int evaluations = 0;
    Calendar complete(41, evaluations);
    Derived base(41, evaluations);
    const Copy initial(short(40));
    Copy copied(initial, 2);
    return evaluations == 2 && complete.fields.value == 42 && complete.fields.day == 5 &&
           base.fields.value == 42 && base.fields.day == 5 && base.other == 7 &&
           Explicit(42).value == 42 && copied.value == 42;
}

static_assert(check());
int main() { return !check(); }
