// N3096 6.5.2.2. The argument separator cannot supply a missing integer value.
void tick(void);
void consume(int a, int b);

void check(int flag) {
    consume(flag ? tick() : tick(), 7); //! error
}
