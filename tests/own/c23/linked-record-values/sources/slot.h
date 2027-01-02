// N3096 6.5.2.2, 6.5.16.1 and 6.8.6.4. Only the initialized union member is read.
union Slot { int code; unsigned int mask; };
union Slot active = { -119 };
union Slot current(void) { return active; }
int read_slot(union Slot s) { return s.code; }
int main(void)
{
    union Slot copy = active;
    if (copy.code != -119) return 1;
    copy.code = 7;
    if (read_slot(active) != -119) return 2;
    copy = active;
    if (copy.code != -119) return 3;
    union Slot result = current();
    return result.code != -119;
}
