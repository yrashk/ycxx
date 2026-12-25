// N3096 6.8.4.1-2. Neither switch entry reaches the closing brace.
static int dispatch(int code, int flag) {
    switch (code) {
    case 2:
        if (flag) return 11;
        else return 13;
    default:
        if (flag) return 17;
        else return 19;
    }
}

int main(void) {
    if (dispatch(2, 1) != 11 || dispatch(2, 0) != 13) return 1;
    return dispatch(5, 1) != 17 || dispatch(5, 0) != 19;
}
