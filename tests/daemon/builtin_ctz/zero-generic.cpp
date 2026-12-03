__extension__ typedef unsigned __int128 u128;
static_assert(__builtin_ctzg((unsigned char)0) == 8);
static_assert(__builtin_ctzg(0u) == 32);
static_assert(__builtin_ctzg((u128)0) == 128);
