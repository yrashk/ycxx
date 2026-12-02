// ycxx frames an exception leaves: their locals are destroyed newest first ([except.ctor]/2) by
// landing pads that then resume unwinding, whoever threw.
int thrower(int);

int destroyed;
struct Noted {
  int id;
  ~Noted() { destroyed = destroyed * 10 + id; }
};

int frames(int x) {
  Noted a{1};
  {
    Noted b{2};
    return thrower(x) + 100;
  }
}

// An exception may not leave a noexcept function: it calls std::terminate ([except.spec]/5),
// even with a handler further out.
int frames_noexcept(int x) noexcept { return thrower(x); }
