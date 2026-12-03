// #2150: the operator-> chain must end in a pointer to a class, through an accessible, usable
// operator-> ([over.ref], [expr.ref]/2, [class.access]).
struct KV {
  int value;
};
struct None {
  KV* p;
};
class Private {
  KV* operator->() const { return nullptr; }
};
struct Deleted {
  KV* operator->() const = delete;
};
struct Scalar {
  int* operator->() const { return nullptr; }
};
struct Loop {
  Loop operator->() const { return *this; }
};

int use(None n, Private p, Deleted d, Scalar s, Loop l) {
  int r = n->value; //! error
  r += p->value; //! error
  r += d->value; //! error
  r += s->value; //! error
  r += l->value; //! error
  return r;
}
