struct Pair { int a; int b; };
struct Box { struct Pair p; int buf[3]; };

extern struct Box mixed;
extern struct Box braced;
extern struct Box flat;
extern struct Box patched;
extern struct Box replaced;
extern struct Box onward;
