// [dcl.fct] and [expr.call]. The alias and ordinary type denote the same unsigned long.
typedef unsigned long Length;
int process(unsigned char *, Length *, const unsigned char *, Length, int);
int relay(unsigned char *out, unsigned long *length, const unsigned char *input,
          unsigned long count, int level) {
    return process(out, length, input, count, level);
}
