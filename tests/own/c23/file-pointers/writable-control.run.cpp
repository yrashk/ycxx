// [basic.start.static]. Both pointer objects initially hold null pointer values.
int *cursor;
static void *saved;
static int value;

int main() {
    if (cursor || saved) return 1;
    cursor = &value;
    saved = cursor;
    *cursor = 23;
    return saved != &value || value != 23;
}
