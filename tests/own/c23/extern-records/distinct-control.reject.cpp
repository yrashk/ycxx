// [basic.scope.scope]. The same name cannot denote objects of these different types.
struct Source { int value; };
struct Target { int value; };
extern struct Source item;
struct Target item = {7}; //! error
