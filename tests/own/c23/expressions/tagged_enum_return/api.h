enum Result { Denied = -31, Pending = 0, Granted = 13 };
struct Reply { int serial; enum Result status; int guard; };

enum Result decide(int);
enum Result approve(struct Reply *);
enum Result reject(struct Reply *);
