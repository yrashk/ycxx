// N3096 §6.5.16p2. The inherited declaration still names a const object.
static const int limit = 10;
extern const int limit;
void update(void) {
    limit = 11; //! error@5:11
}
