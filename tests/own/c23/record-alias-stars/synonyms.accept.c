// N3096 6.7.2.1 and 6.7.8. Each synonym preserves the original nominal type.
typedef union Payload { int code; unsigned long value; } Payload;
typedef Payload Content;
typedef struct { int id; } Key;
typedef Key KeyAlias;
struct Row {
    Content *data;
    const KeyAlias *key;
};
