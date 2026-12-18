// N3096 §§6.2.2p4, 6.9.2p1–2. A tentative definition on either side
// of the initialized one must preserve the initializer.
static int first = 13;
extern int first;
static int first;

static unsigned second;
extern unsigned int second;
static unsigned int second = 29;

static const int limit = 42;
extern const int limit;

int main(void) {
    if (first != 13 || second != 29) return 1;
    if (first + second != limit) return 2;
    return 0;
}
