// N3096 6.5.2.2. A void call cannot supply an integer argument.
void tick(void);
int read_int(int value);

int check(void) {
    return (read_int)((tick)()); //! error
}
