// N3220 6.7.3.4p4,5,13. The pointer still refers to the same tag after completion.
struct Entry;
typedef struct Entry *Handle;
enum State : int;
struct Entry { int state; };
struct Entry;
typedef struct Entry *Handle;
enum State : signed int;
