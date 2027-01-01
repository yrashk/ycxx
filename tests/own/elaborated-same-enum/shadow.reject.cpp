// [basic.lookup.elab]. Lookup finds the nearer typedef before reaching the enum.
typedef enum Level { Low, High } Level;
namespace detail {
typedef int Level;
enum Level select(); //! error
}
