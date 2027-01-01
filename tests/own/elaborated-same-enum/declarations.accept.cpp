// [dcl.typedef] and [basic.lookup.elab]. Each spelling redeclares the same entity.
typedef enum Signal { Off, On } Signal;
typedef enum Signal Signal;
Signal read_signal(void);
enum Signal read_signal(void);
