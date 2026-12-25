// [dcl.link] and [dcl.fct]. Observe the exported array and its adjusted parameter.
extern "C" {
extern int values[2];
int update(int *a);
}

int main() {
    if (update(values) != 13) return 1;
    return values[0] != 5 || values[1] != 13;
}
