// N3096 6.7.10 and 6.9.2. An empty initializer supplies a null pointer value.
extern int *cursor;
int *cursor = {}, data[2], count;
static void *opaque = {};
extern void *opaque;
const int *const fixed = {};

int main(void) {
    if (cursor || opaque || fixed || count) return 1;
    cursor = data;
    opaque = cursor;
    ++cursor;
    *cursor = 29;
    return opaque != data || data[1] != 29;
}
