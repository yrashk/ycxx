// [dcl.init.aggr]/13: an omitted member can require the initializer being checked.
struct Copy;
extern Copy copy;
struct Copy {
  const Copy& first = copy;
  const Copy& second = Copy{};  //! error
};
Copy copy{copy, copy};

struct Designated;
extern Designated designated;
struct Designated {
  const Designated& first = designated;
  const Designated& second = Designated{.first = designated};  //! error
};
Designated designated{designated, designated};
