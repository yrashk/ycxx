// PEER: observer.cpp
// N3096 6.7.6.3. A C++ caller supplies contiguous rows.
int combine(int (*rows)[3]) {
    rows[1][1] += rows[0][2];
    return rows[1][0];
}
