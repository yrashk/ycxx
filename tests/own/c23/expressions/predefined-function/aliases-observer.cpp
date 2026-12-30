struct Node { int value; };

extern "C" int exercise_aliases(Node *, int);

static int calls;
static bool failed;

extern "C" void observe_aliases(int i, int signature, unsigned long size, const char *text) {
    static constexpr char bare[] = "test";
    static constexpr char full[] = "int test(Handle, Node *, struct Node *, const Index)";
    ++calls;
    if (i != 53 || !text || size != (signature ? sizeof(full) : sizeof(bare))) {
        failed = true;
        return;
    }
    const char *expected = signature ? full : bare;
    for (unsigned long n = 0; n < size; ++n)
        if (text[n] != expected[n]) failed = true;
}

int main() {
    Node node{17};
    if (exercise_aliases(&node, 53) != 53) return 1;
    return failed || calls != 1;
}
