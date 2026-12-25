// [dcl.link] and [lex.string]. Both declarations use the same GNU assembler name.
extern "C" {
int bridge(int) __asm__("" "wire_" "step");
int bridge(int) __asm("wire_step");
int forward_step(int value) { return bridge(value); }
}
