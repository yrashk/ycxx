// PEER: observer.cpp
// N3096 6.7.6.3. The synonym adjusts to an element pointer as a parameter.
typedef int Row[2];
typedef Row Pair;
Pair values = {5, 8};

int update(Pair a) {
    a[1] += a[0];
    return a[1];
}
