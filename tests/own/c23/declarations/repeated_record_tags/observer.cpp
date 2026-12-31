#include "first.h"
extern "C" {
int read_code(const Envelope *);
unsigned long envelope_size(void);
unsigned long archive_size(void);
int envelope_tail(void);
int archive_tail(void);
}

int main() {
    Envelope message{11, {-31}, 59};
    if (read_code(&message) != -31)
        return 1;
    if (envelope_size() != sizeof(Envelope) || archive_size() != sizeof(Archive))
        return 2;
    if (envelope_tail() != __builtin_offsetof(Envelope, tail))
        return 3;
    return archive_tail() != __builtin_offsetof(Archive, tail);
}
