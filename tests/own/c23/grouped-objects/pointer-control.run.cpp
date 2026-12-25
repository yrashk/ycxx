// [dcl.meaning]. Grouping preserves the declarator and its initializer.
int main() {
    int (value) = 13, (*p) = &value, (row)[2] = {1, 2};
    (*p) += row[1];
    return value != 15;
}
