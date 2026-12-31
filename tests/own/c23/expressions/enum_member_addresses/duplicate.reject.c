// N3220 6.5.2.1 and 6.7.7.2. Compatible pointer associations conflict even when unselected.
enum Mode { initial = -1, final_mode };
struct Entry { const enum Mode frozen; };
int bad(void) {
    return _Generic(&((struct Entry *)0)->frozen, enum Mode *: 1, int *: 2, default: 0); //! error:67
}
