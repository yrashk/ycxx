// N3096 6.2.7 and 6.5.9. A pointer comparison needs no definition of End.
typedef struct End Handle;
extern Handle *slot;
int main(void) { return slot != nullptr; }
