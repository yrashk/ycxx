// N3220 6.2.7 and 6.7.7.4. The definition must agree with the prototype.
struct Event { int code; };
struct Other { int code; };
int accept(struct Event);
int accept(struct Other item) { return item.code; } //! error:5
