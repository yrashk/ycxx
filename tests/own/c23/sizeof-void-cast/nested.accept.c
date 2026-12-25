// N3096 6.5.4 and 6.6. Nested casts discard the left operand of the comma.
static_assert(sizeof((void)(void)1, (short)2) == sizeof(short));
