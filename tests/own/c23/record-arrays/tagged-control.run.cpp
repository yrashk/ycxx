// [dcl.array] and [expr.sub]. The last element and following scalar are separate objects.
struct Event { int id; char flag; };
struct Ring { char head; Event slots[3]; int tail; };
int main() {
    Ring ring{};
    ring.slots[2].id = 17;
    ring.tail = 23;
    return ring.slots[2].id != 17 || ring.tail != 23;
}
