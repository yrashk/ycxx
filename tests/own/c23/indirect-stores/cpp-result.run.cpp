// C++ [expr.ass]. The assignment result designates the updated object.
static int update(int *p) {
    int *q = &(*p = 7);
    if (q != p)
        return 1;
    (*q) += 1;
    return *p;
}

int main() {
    int values[] = {3, 5};
    if (update(&values[1]) != 8)
        return 1;
    if (values[0] != 3 || values[1] != 8)
        return 2;
    return 0;
}
