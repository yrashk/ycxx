// [class.free], [basic.stc.dynamic.allocation]/1, [basic.stc.dynamic.deallocation]/2,
// [expr.new]/12, [expr.delete]/9-10: a class's own allocation functions hide the global ones,
// are static, and have the signatures every allocation or deallocation function has.
using Size = decltype(sizeof(0));
struct Arena {};

struct Placed {
  void* operator new(Size, Arena*);
};
struct FromBase : Placed {};
FromBase* hidden() { return new FromBase; } //! error
FromBase* placed(Arena* a) { return new (a) FromBase; }

struct Virtual {
  virtual void* operator new(Size); //! error
};

struct Qualified {
  void* operator new(Size) const; //! error
};

struct Result {
  int operator new(Size); //! error
};

struct First {
  void* operator new(int, Arena*); //! error
};

struct Release {
  void operator delete(int*); //! error
};

struct OneParameter {
  template <class T>
  void* operator new(T); //! error
};

struct OnlyPlacementDelete {
  void operator delete(void*, Arena*);
};
void release(OnlyPlacementDelete* p) { delete p; } //! error

struct Private {
 private:
  void operator delete(void*);
};
void release(Private* p) { delete p; } //! error
