// [dcl.link] and [dcl.fct]. Plain and attributed prototypes retain a single signature.
extern "C" {
char *duplicate_text(const char *) __attribute__((__malloc__, __nonnull__(1)));
char *duplicate_text(const char *);
void *reserve_bytes(unsigned long) __attribute__((malloc));
}
