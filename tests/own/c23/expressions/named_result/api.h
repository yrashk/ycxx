struct Frame;
typedef struct Frame Item;
typedef struct Seal Token;

struct Frame *identity(Item *);
Item *current(struct Frame **);
const struct Frame *observe(const Item *const *);
const Item *as_const(struct Frame *);
struct Seal *pass_token(Token *);
Token *read_token(struct Seal **);

struct Frame {
    int serial;
    int payload;
};
