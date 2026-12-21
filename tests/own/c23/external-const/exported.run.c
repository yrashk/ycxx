// PEER: observer.cpp
// N3096 6.2.2 and 6.9.2. File-scope const does not imply internal linkage.
const int weights[] = {7, -3};
const char letters[3] = {'a', 'b'};
const char label[] = "tag";
const unsigned short zeros[2];

const int *published(void) {
    return weights;
}
