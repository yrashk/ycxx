// N3096 6.5.3.4, 6.7.2.1 and 7.21. The tail contributes alignment and no elements.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

struct Note { int id; char kind; unsigned char payload[]; };
typedef struct Note Message;
struct Row { int key; int value; };
struct Page { char kind; struct Row rows[]; };

enum { Payload = __builtin_offsetof(Message, payload) };
enum { Rows = __builtin_offsetof(struct Page, rows) };

int payload_offset(void) { return Payload; }
unsigned long note_size(void) { return sizeof(struct Note); }
unsigned long note_alignment(void) { return alignof(Message); }
int rows_offset(void) { return Rows; }
unsigned long page_size(void) { return sizeof(struct Page); }
unsigned long page_alignment(void) { return alignof(struct Page); }
