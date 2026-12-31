// N3220 6.2.7 and 6.5.2.1. The selected expression runs without accessing the volatile field.
// EXIT: 0
enum Mode { regular = -1, special };
enum Kind { basic = -1, extra };
struct Entry { volatile enum Mode live; };
int main(void) {
    return _Generic(&((struct Entry *)0)->live, volatile enum Kind *: 1, volatile enum Mode *: 0, default: 2);
}
