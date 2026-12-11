// #2888, [expr.cast] and [expr.reinterpret.cast]
void one_dimensional_from_object(int* source) noexcept {
    auto pointer = static_cast<int (*)[4]>(source); //! error
    (void)pointer;
}

void one_dimensional_to_object(int (*source)[4]) noexcept {
    auto pointer = static_cast<int*>(source); //! error
    (void)pointer;
}

void two_dimensional_from_object(const volatile int* source) noexcept {
    auto pointer = static_cast<const volatile int (*)[2][3]>(source); //! error
    (void)pointer;
}

void two_dimensional_to_object(const volatile int (*source)[2][3]) noexcept {
    auto pointer = static_cast<const volatile int*>(source); //! error
    (void)pointer;
}
