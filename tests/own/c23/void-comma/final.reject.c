// N3096 6.5.17p2 and 6.8.6.4. A final void call leaves no value to return.
void tick(void);
int next(void) {
    return tick(), tick(); //! error
}
