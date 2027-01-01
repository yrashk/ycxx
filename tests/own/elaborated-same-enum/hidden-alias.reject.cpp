// [basic.lookup.elab]. Skipping the object still leaves an unrelated typedef.
typedef enum Flag { Clear, Set } Mask;
namespace panel {
int Mask;
enum Mask read_mask(); //! error
}
