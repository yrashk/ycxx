// N3096 6.2.7 and 6.5.9. The receiver checks the exact pointer and signed argument.
struct Token { int value; };
typedef const struct Token *View;
static struct Token token = { 19 };

int from_first(View item, int code);
int from_second(int code, View item);

int check_first(View item, int code) {
    if (item == nullptr) return code == -31 ? 5 : 0;
    if (item != &token || code != 7) return 0;
    return item->value + code;
}

int check_second(int code, View item) {
    if (item == nullptr) return code == 11 ? 9 : 0;
    if (item != &token || code != -13) return 0;
    return item->value + code;
}

int main(void) {
    if (from_first(&token, -13) != 6) return 1;
    if (from_first(nullptr, 11) != 9) return 2;
    if (from_second(7, &token) != 26) return 3;
    return from_second(-31, nullptr) != 5;
}
