// N3096 6.7.6.3. An array of pointer elements adjusts to a double pointer.
void change(int **items);

void change(int *items[static 2]) {
    *items[1] = *items[0] + 3;
    items[0] = items[1];
}

int main(void) {
    int a = 2, b = 7;
    int *data[] = {&a, &b};
    change(data);
    return a != 2 || b != 5 || data[0] != &b;
}
