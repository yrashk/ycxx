// N3096 6.2.2p2 and 6.5.3.2p3. A separate translation unit observes object identity.
// PEER: observer.cpp
int reading = 17;
int inspect(int *p);

int main(void) {
    return inspect(&reading);
}
