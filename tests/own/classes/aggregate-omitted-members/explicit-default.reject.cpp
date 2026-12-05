// [dcl.init.aggr]/6, [over.match.list]: an omitted element is copy-list-initialized.
struct ExplicitDefault {
  explicit ExplicitDefault() noexcept {}
};

struct ConditionalDefault {
  template<class T = int>
  explicit(sizeof(T) > 1) ConditionalDefault() noexcept {}
};

struct PlainRecord {
  int first;
  ExplicitDefault second;
};

struct ConditionalRecord {
  int first;
  ConditionalDefault second;
};

struct ArrayRecord {
  int first;
  ExplicitDefault second[2];
};

void reject_explicit_defaults() {
  PlainRecord plain{1}; //! error
  ConditionalRecord conditional{1}; //! error
  ArrayRecord array{1}; //! error
}
