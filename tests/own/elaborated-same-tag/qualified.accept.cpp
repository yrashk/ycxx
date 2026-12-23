// [basic.lookup.elab] and [basic.lookup.qual]. Lookup ends in the nested namespace.
namespace api::detail {
typedef struct Record Record;
struct Record { int value; };
}
api::detail::Record *identity(struct api::detail::Record *p) { return p; }
