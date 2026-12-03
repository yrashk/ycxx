static_assert(__builtin_ctzg(true) == 0);
static_assert(__builtin_clzg(true) == 0);
static_assert(__builtin_clzg(false, 5) == 5);
static_assert(__builtin_popcountg(true) == 1);
