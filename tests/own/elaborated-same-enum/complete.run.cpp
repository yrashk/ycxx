// [dcl.typedef] and [basic.lookup.elab]. The prototype and definition name one result type.
// EXIT: 0
typedef enum Signal { Off, On } Signal;
typedef enum Signal Signal;
Signal read_signal(void);
enum Signal read_signal(void) { return On; }
int main() { return read_signal() != On; }
