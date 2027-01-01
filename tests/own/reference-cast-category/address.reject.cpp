// [conv.qual]. The built-in address operator preserves the const qualification.
struct Item {};
void bad(Item& item) {
    Item *p = &((const Item&)item); //! error
}
