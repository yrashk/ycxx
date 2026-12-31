// Peer C++ object for the native C caller.
extern "C" {
int change_literal(int *address)
{
    int before = *address;
    *address = before + 31;
    return *address;
}
}
