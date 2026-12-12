// [expr.delete], [class.free]: deletion through a virtual destructor releases storage with the
// dynamic type's deallocator, but the static type's usual deallocator is still looked up, and
// access and deletion are checked there.
struct Hidden {
  virtual ~Hidden() = default;
  void release() noexcept { delete this; }

private:
  static void operator delete(void*) noexcept;
};
void destroy(Hidden* object) { delete object; } //! error

struct Derived : Hidden {
  static void operator delete(void*) noexcept;
};
void destroy(Derived* object) { delete object; }

struct Removed {
  virtual ~Removed();
  static void operator delete(void*) = delete;
};
void destroy(Removed* object) { delete object; } //! error
