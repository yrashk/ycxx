// [conv.qual]. The intermediate pointer lacks the required const qualifier.
void check(int **p) {
    const int **q = p; //! error
}
