// N3096 6.7.6. Parentheses preserve the names and the types of the earlier declarations.
extern int count;
extern int *cursor;
extern int data[3];
int ((count)) = 3, ((*cursor)) = &count, ((data))[3] = {7, 11};

int main(void) {
    if (cursor != &count || *cursor != 3 || data[2]) return 1;
    cursor = data;
    *cursor = 19;
    return data[0] != 19 || data[1] != 11 || count != 3;
}
