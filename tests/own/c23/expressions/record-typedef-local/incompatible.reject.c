// N3220 6.2.7, 6.5.17.2 and 6.7.11. Even a null-valued pointer retains its pointee type.
typedef struct { int count; } Packet;
typedef struct { int count; } Other;
int check(void)
{
    Other *source = 0;
    Packet *spare = nullptr, *cursor = source;
    return cursor == 0;
}
//! error[ycxx]@7:40
//! error[gcc]@7:40
//! error[clang]@7:31
