extern int public_step(int);
extern int public_step(int) __asm__("" "wire_" "step") __attribute__((__nothrow__));
extern int public_step(int);
extern int public_step(int) __asm__("wire_step");
extern int public_probe(int) __asm("wire_" "probe");
