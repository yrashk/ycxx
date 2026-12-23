// [basic.lookup.qual] and [dcl.type.elab]. Only the source namespace declares a class.
namespace source { struct Item; }
namespace client { typedef source::Item Item; }
int inspect(struct client::Item *); //! error
