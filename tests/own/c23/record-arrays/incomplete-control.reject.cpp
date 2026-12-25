// [class.mem] and [dcl.array]. The array has an incomplete element type.
struct Item;
struct List {
    Item items[3]; //! error:10
};
