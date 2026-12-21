// N3096 6.5.16. The pointed-to row has const elements.
void change(const int a[][3]) {
    a[0][1] = 9; //! error
}
