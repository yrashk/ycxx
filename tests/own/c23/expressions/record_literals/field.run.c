// N3096 6.5.2.3, 6.5.2.5 and 6.7.10. A direct member read yields the initialized int.
// EXIT: 0
struct Pair { int first; int last; };

int main(void) {
    return (struct Pair){}.first;
}
