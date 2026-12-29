// N3096 6.3.2.1 and 6.5.16. A const member prevents assignment of the whole object.
struct Label { int amount; const int id; };
int invalid(struct Label *out, const struct Label *source) {
    *out = source[0]; //! error:10
    return 0;
}
