// N3096 6.3.1.4 and 6.5.16.1. Store a signed argument through the global receiver.
// PEER: fixed.cpp
// EXIT: 0
struct Row { int tag; double d[3]; };
struct Row *current;

void store(int value)
{
    current->d[1] = value;
}
