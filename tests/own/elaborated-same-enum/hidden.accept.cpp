// [basic.lookup.elab]. A nearer object does not supply a type.
typedef enum Level { High, Low } Level;
namespace display {
int Level;
::Level select(enum Level value) { return value; }
}
