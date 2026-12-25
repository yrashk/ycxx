// N3220 6.3.2.3, 6.5.10, 6.7.7.2 and 6.7.11. Only initialized pointers are read.
// EXIT: 0
typedef struct { int count; } Packet;
typedef Packet Message;

int first_slot(void)
{
    Message *cursor = nullptr, *spare;
    return cursor == 0;
}

int later_slot(void)
{
    Packet *spare, *cursor = 0;
    return cursor == 0;
}

int main(void)
{
    Message *start = 0, *finish = nullptr;
    if (first_slot() != 1) return 1;
    if (later_slot() != 1) return 2;
    return start != 0 || finish != 0;
}
