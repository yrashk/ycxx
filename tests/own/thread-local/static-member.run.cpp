// [dcl.stc], [class.static.data]. An out-of-class definition repeats
// thread_local. Access through an object names that same thread's member.
struct Counter {
  static thread_local int value;
};

thread_local int Counter::value = 41;

int main() {
  Counter first;
  Counter second;
  return ++first.value != 42 || second.value != 42 || &first.value != &Counter::value;
}
