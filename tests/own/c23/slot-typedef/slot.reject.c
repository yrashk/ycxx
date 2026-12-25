// N3096 6.7.3 and 6.5.16. Qualifying the alias makes each slot const.
typedef int *Pair[2];
void clear(const Pair items) {
    items[0] = nullptr; //! error
}
