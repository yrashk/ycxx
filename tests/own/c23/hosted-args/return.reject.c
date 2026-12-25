// N3096 6.8.6.4. An explicit return from this function needs a value.
// FLAGS: -pedantic-errors
int main(int argc, char **argv) {
    return; //! error
}
