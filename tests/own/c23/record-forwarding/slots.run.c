// N3096 6.3.2.1p2 and 6.5.2.2p2,6,8. Read the pointer from either parameter position.
// PEER: observe.c
typedef const struct Token *View;

int check_first(View item, int code);
int check_second(int code, View item);

int from_first(View const item, int code) {
    return check_second(code, item);
}

int from_second(int code, View const item) {
    return check_first(item, code);
}
