// N3220 6.5.3.2 and 6.5.7. Taking the address still requires a complete element type.
struct Node;
int bad(struct Node *p) {
    return p == &p[1]; //! error:19
}
