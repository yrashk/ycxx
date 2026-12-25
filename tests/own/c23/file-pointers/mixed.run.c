// N3096 6.7.6.1 and 6.9.2. Each declarator contributes its own type.
int *cursor, count, data[3], *saved;
extern int *cursor;
int *cursor;

static void advance(void) {
    ++cursor;
    ++count;
}

int main(void) {
    if (cursor || saved || count || data[1]) return 1;
    cursor = data;
    saved = cursor;
    *cursor = 11;
    advance();
    *cursor = 23;
    if (count != 1 || saved != data || cursor != data + 1) return 2;
    if (data[0] != 11 || data[1] != 23 || data[2]) return 3;
    cursor = nullptr;
    return cursor != nullptr || *saved != 11;
}
