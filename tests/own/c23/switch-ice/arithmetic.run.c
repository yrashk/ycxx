// N3220 §§6.5.4.4, 6.5.5, 6.6p8, 6.8.5.3. sizeof does not increment n.
int dispatch(int n) {
    switch (n) {
    case (int)(sizeof(n++) / sizeof(int)): return n;
    case (unsigned short)(2 + 3 * 4): return 21;
    case (3 << 4) - 5: return 22;
    case -19 % 5: return 23;
    }
    return 0;
}

int main(void) {
    if (dispatch(1) != 1 || dispatch(14) != 21) return 1;
    if (dispatch(43) != 22 || dispatch(-4) != 23) return 2;
    if (dispatch(20) != 0) return 3;
    return 0;
}
