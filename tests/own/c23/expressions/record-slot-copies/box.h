struct Pair { int key; int delta; };
struct Box { int offset; struct Pair slots[3]; int guard; };
