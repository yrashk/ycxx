// PEER: provider.cpp
// N3096 6.2.2 and 6.5.2.2. The prototype names an externally defined function.
int advance(int value, int delta);

int main(void) {
    return ((advance))((advance)(7, 5), -3) != 9;
}
