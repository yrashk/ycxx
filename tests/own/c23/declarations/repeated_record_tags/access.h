int read_code(const struct Envelope *p) {
    return (&p->data)->code;
}

unsigned long envelope_size(void) { return sizeof(struct Envelope); }
unsigned long archive_size(void) { return sizeof(struct Archive); }

enum { EnvelopeTail = __builtin_offsetof(struct Envelope, tail) };
enum { ArchiveTail = __builtin_offsetof(struct Archive, tail) };

int envelope_tail(void) { return EnvelopeTail; }
int archive_tail(void) { return ArchiveTail; }
