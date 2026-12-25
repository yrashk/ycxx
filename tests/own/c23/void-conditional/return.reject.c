// N3096 6.3.2.2. A void conditional supplies no integer return value.
void tick(void);

int check(int flag) {
    return flag ? tick() : tick(); //! error
}
