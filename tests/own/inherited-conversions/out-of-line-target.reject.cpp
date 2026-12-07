// #3306 [class.conv.fct]. The conversion-type-id selects the declaration to define.

struct Box { operator int() const; };
Box::operator long() const { return 42; } //! error: declares no member
