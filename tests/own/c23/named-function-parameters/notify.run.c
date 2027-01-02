// N3096 6.9.1 example 2 and 6.5.2.2. Discard a returned int, then call a void callback.
// EXIT: 0
static int total;
int tick(void) { ++total; return 17; }
void add(int n) { total = total + n; }
void g(int cb(void));
void g(int (*cb)(void)) { cb(); }
void send(void (*)(int), int);
void send(void sink(int), int n) { sink(n); }
int main(void)
{
    g(tick);
    if (total != 1) return 1;
    send(add, 31);
    return total != 32;
}
