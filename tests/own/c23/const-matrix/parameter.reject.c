// N3096 6.5.2.2. A const matrix cannot supply writable rows.
void change(int rows[][3]);

void check(void) {
    const int rows[2][3] = {{1}, {2}};
    change(rows); //! error:12
}
