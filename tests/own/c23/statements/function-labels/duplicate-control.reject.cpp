// [stmt.label]. The second label is in the same function.
int bad(int x) {
retry:
    ++x;
    {
    retry: //! error
        return x;
    }
}
