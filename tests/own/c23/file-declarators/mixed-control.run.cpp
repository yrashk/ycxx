// [dcl.decl.general], [dcl.init.aggr]. Separate initializers and array bounds.
int first = 17, rows[3] = {}, pending, later[2] = {1, 2}, last = 25;

int main() {
    if (first + last != 42 || pending != 0) return 1;
    return rows[2] != 0 || later[0] != 1 || later[1] != 2;
}
