// PARITY: #3142. AArch64 runtime stack allocation is tracked there.
// REQUIRES: linux-x86_64

static_assert(__has_builtin(__builtin_alloca));
using Size = decltype(sizeof(0));

[[gnu::noinline]] bool verify_buffers(const unsigned char* first, Size first_size,
                                     const unsigned char* second, Size second_size,
                                     unsigned a, unsigned b, unsigned c, unsigned d) {
    if (a != 25 || b != 37 || c != 53 || d != 67) return false;
    for (Size i = 0; i < first_size; ++i)
        if (first[i] != (i & 7) + 25) return false;
    for (Size i = 0; i < second_size; ++i)
        if (second[i] != (i & 3) + 37) return false;
    return true;
}

[[gnu::noinline]] bool check_allocations(Size input) {
    Size first_size = 4096 + input;
    Size second_size = 4096 + input * 2;
    auto* first = static_cast<unsigned char*>(__builtin_alloca(first_size));
    for (Size i = 0; i < first_size; ++i)
        first[i] = (i & 7) + 25;
    auto* second = static_cast<unsigned char*>(__builtin_alloca(second_size));
    for (Size i = 0; i < second_size; ++i)
        second[i] = (i & 3) + 37;
    if (first == second) return false;
    if ((reinterpret_cast<unsigned long>(first) | reinterpret_cast<unsigned long>(second)) & 15) return false;
    return verify_buffers(first, first_size, second, second_size, 25, 37, 53, 67);
}

int main(int argc, char**) {
    for (int i = 0; i < 64; ++i)
        if (!check_allocations(argc + i + 1)) return 1;
    return 0;
}
