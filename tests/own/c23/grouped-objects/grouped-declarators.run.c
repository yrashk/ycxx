int main(void) {
    int (value) = 13, (*p) = &value, (row)[2] = {1, 2};
    (*p) += row[1];
    return value != 15;
}
