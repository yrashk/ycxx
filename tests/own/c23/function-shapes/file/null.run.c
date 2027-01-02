// N3096 6.3.2.3 and 6.9.2. Never invoke an empty slot.
// EXIT: 0
int ping(void) { return 73; }
int (*current)(void) = ping;
int main(void)
{
    current = nullptr;
    if (current) return 1;
    current = &ping;
    if (!current) return 2;
    current = 0;
    return current != nullptr;
}
