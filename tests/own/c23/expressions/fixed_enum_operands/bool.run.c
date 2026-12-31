// N3220 6.7.3.3 and 6.3.1.1. Both enumerators read as their declared values and promote to int.
// EXIT: 0
enum Gate : bool { closed, opened };
int read_closed(void) { return closed; }
int read_opened(void) { return opened; }
int main(void) {
    if (read_closed() != 0) return 1;
    if (read_opened() != 1) return 2;
    if (closed - opened != -1) return 3;
    return 0;
}
