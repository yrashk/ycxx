// N3096 6.2.4, 6.5.2.5, 6.7.10 and 6.8.6.1. The jump stays in one block.
// PEER: revisit-peer.cpp
// EXIT: 0
void examine(int *value);

int revisit(int n) {
again:
    examine(&(int){n});
    n = n + 1;
    if (n < 15) goto again;
    return n;
}
