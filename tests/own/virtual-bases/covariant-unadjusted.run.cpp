// EXIT: 0
// [class.virtual]/8–9. The override's result already points to its first base.
struct ResultBase {
  int value = 29;
};
struct Result : ResultBase {
  int extra = 47;
};
struct Primary {
  virtual int marker() { return 31; }
};
struct Interface {
  virtual const ResultBase* pointer(bool present) { return nullptr; }
  virtual const ResultBase& reference();
};
struct Override : Primary, Interface {
  Result result;
  Result* pointer(bool present) override { return present ? &result : nullptr; }
  Result& reference() override { return result; }
};

const ResultBase& Interface::reference() {
  static ResultBase fallback;
  return fallback;
}
const ResultBase* from_pointer(Interface& object, bool present) { return object.pointer(present); }
const ResultBase& from_reference(Interface& object) { return object.reference(); }

int main() {
  Override object;
  const ResultBase* expected = &object.result;
  Interface* receiver = &object;
  if (static_cast<void*>(receiver) == static_cast<void*>(&object)) return 1;
  if (static_cast<const void*>(expected) != static_cast<const void*>(&object.result)) return 2;
  if (from_pointer(object, false) != nullptr || from_pointer(object, true) != expected) return 3;
  if (&from_reference(object) != expected || object.pointer(true) != &object.result) return 4;
  return object.reference().extra == 47 && object.marker() == 31 ? 0 : 5;
}
