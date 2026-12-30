// N3096 6.3.2.1p2 and 6.5.2.3p3. The pointer member is const, its target is mutable.
// EXIT: 0
struct Socket {
    int *output;
};

struct Rack {
    struct Socket sockets[1];
};

static int reading = 11;
static const struct Rack rack = { { { &reading } } };

int main(void) {
    *rack.sockets[0].output = 37;
    return reading != 37;
}
