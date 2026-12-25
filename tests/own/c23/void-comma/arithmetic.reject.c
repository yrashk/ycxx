// N3096 6.5.6. Addition requires a value from the call before the comma.
void tick(void);
int next(void) {
    return tick() + 1, 2; //! error
}
