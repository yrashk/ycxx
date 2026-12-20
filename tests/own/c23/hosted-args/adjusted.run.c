// N3096 6.7.6.3. The array parameter adjusts to match the prototype.
static int inspect(int count, char **items);

static int inspect(int count, char *items[]) {
    char **end = items + count;
    if (end - items != count || *end != nullptr) return 1;
    if (count > 0 && items[count - 1] == nullptr) return 2;
    return 0;
}

int main(int count, char *arguments[]) {
    return inspect(count, arguments);
}
