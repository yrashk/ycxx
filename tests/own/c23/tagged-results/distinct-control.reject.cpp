// [over.load]. Different result types alone do not distinguish overloads.
struct Left { int value; };
struct Right { int value; };
struct Left *select_item();
struct Right *select_item(); //! error:15
