struct Calendar {
    int value;
    constexpr Calendar(short input) : value(input) {}
    static constexpr Calendar from_days(int input) { return Calendar(short(input)); }
    Calendar(Calendar&&) = delete;
    Calendar(const Calendar&) = default;
    constexpr Calendar(int input) : Calendar(from_days(input)) {} //! error: deleted
};
