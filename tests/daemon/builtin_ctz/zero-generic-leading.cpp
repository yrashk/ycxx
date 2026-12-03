__extension__ typedef unsigned __int128 u128;
static_assert(__builtin_clzg((unsigned short)0) == 16);
static_assert(__builtin_clzg(0ull) == 64);
static_assert(__builtin_clzg((u128)0) == 128);
