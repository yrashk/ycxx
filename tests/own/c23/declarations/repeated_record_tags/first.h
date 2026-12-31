struct Brief { int code; };
struct Detailed { long sequence; unsigned flags; };
struct Envelope { int lead; struct Brief data; int tail; };
struct Archive { int lead; struct Detailed data; int tail; };
