// N3096 6.2.1 and 6.2.3. Hide a scalar alias and an object, then restore both.
typedef int Slot;

int main(void) {
    Slot value = 7;
    int marker = 9;
    {
        typedef int *Slot, *const marker, Count;
        typedef Slot Link;
        marker first = &value;
        Link p = first;
        Count step = 6;
        *p = *p + step;
    }
    Slot result = value + marker;
    return result != 22;
}
