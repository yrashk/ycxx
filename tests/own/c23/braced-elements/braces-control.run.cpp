// [dcl.init.aggr] and [dcl.init.list]. Each nested list initializes one element.
int main() {
    int values[] = {{3}, {}, {7,}};
    if (sizeof values != 3 * sizeof(int)) return 1;
    return values[0] != 3 || values[1] || values[2] != 7;
}
