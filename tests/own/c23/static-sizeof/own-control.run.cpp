// [expr.sizeof]. The completed array type supplies its own byte count.
int main() {
    int source[3];
    static int row[sizeof source / sizeof source[0]] = {sizeof row / sizeof row[0]};
    return row[0] != 3 || row[1] || row[2];
}
