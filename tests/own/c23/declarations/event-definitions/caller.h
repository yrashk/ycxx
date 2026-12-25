int main(void) {
    struct Tick tick = {-73};
    Entry event = {17, -11};
    struct Triple t = {2, 7, -13};
    Block q = {5, -7, 11, 13};
    if (read_tick(tick) != -73) return 1;
    if (push(&event, event) || event.time != 17 || event.change != -11) return 2;
    if (weigh(t) != -51) return 3;
    if (snapshot(41, q) != 36 || q.a != 5) return 4;
    return snapshot(-2, q) != -7;
}
