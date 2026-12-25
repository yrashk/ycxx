// N3096 6.2.7. The visible complete declaration supplies the outer bound.
extern int values[3][2];
int values[][2] = {{1}, {2, 3}};

int main(void) {
    if (sizeof values != 3 * sizeof values[0]) return 1;
    return values[1][1] != 3 || values[2][0] || values[2][1];
}
