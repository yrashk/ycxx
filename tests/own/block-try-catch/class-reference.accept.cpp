// [except.handle]/3, /15–16: a handler of reference to class type names the exception object
// itself, with any cv-qualification, and may follow or precede handlers of other types.
struct Plain {
  int code;
};
struct Base {
  virtual ~Base();
  virtual int code() const;
};
struct Derived : Base {
  int code() const override;
};

void work();
int report(int);

int handle() {
  try {
    work();
  } catch (Derived& derived) {
    return derived.code();
  } catch (const Base& base) {
    return base.code();
  } catch (const volatile Plain& plain) {
    return plain.code;
  } catch (int value) {
    return value;
  } catch (...) {
    return -1;
  }
  return 0;
}

// A handler's class may come from a template argument.
template <class E>
int guarded() {
  try {
    work();
  } catch (const E& e) {
    return report(e.code);
  }
  return 0;
}

int use() { return guarded<Plain>(); }
