// N3096 6.7.3. Qualification of the alias reaches the integer elements.
typedef short Grid[2][2];
static const Grid values = {{3, 5}, {7, 9}};

int main(void) {
    const short *row = values[1];
    return row[0] != 7 || row[1] != 9;
}
