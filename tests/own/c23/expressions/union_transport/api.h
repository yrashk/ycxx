union U { int x; int y; };
union Bits { signed int delta : 13; unsigned int code : 19; };

union U echo_word(union U value);
union Bits echo_bits(union Bits value);
int read_x(union U value);
int read_y(union U value);
int read_delta(union Bits value);
int read_code(union Bits value);
int forward(union U word, union Bits bits);
int observe(union U word, union Bits bits);
