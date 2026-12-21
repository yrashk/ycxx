// [dcl.link] and [dcl.fct]. Both languages adjust only the outer dimension.
extern "C" int overwrite(int rows[][2]);

extern "C" int exchange(int rows[3][2]) {
    rows[1][0] = 11;
    return overwrite(rows);
}
