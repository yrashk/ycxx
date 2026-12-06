// [except.pre]: the protected region includes the constructor's initializer list.
// [basic.scope.param]: the function's parameters remain visible in each handler.
int input(int value);

struct Record {
  int value;
  explicit Record(int initial);
  ~Record() noexcept(false);

  friend int read(const Record& record) try {
    return record.value;
  } catch (...) {
    return -1;
  }

  int after_friend() const { return value; }
};

Record::Record(int initial) try : value{input(initial)} {
} catch (...) {
  auto identity = [initial] { return initial; };
  (void)identity();
}

Record::~Record() noexcept(false) try {
} catch (...) {
  return;
}

struct InlineRecord {
  int value;

  InlineRecord(int initial) try : value(initial) {
  } catch (...) {
    (void)initial;
  }

  constexpr int after_constructor() const { return value; }
};

int trailing_declaration() { return 3; }
