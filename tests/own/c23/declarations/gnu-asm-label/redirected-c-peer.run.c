// REQUIRES: linux-x86_64
// PARITY: #3424 covers other native object formats.
// PEER: provider.c
// EXIT: 58

#define WIRE_LABEL(suffix) __asm__("" "wire_" suffix)

extern int public_step(int);
extern int public_step(int value) WIRE_LABEL("step") __attribute__((__nothrow__));
extern int public_step(int);
extern int public_step(int) __asm__("wire_step");
extern int public_probe(int) __asm("wire_" "probe");

int through_probe(int value)
{
    return public_probe(value);
}

int main(void)
{
    return public_step(23);
}
