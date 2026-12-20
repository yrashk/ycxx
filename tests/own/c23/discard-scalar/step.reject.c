// N3096 6.5.16.2 and 6.8.5.3. Even an unreachable step cannot add two pointers.
void check(int *p) {
    for (; 0; !p || (p += p)) {} //! error:24
}
