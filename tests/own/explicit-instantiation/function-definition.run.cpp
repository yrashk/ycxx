// [temp.explicit]. Emit the specialization for a caller in another unit.
// PEER: function-caller.cpp
template<class T> T offset(T value) { return value + 4; }
template int offset<>(int);

int call_offset();
int main() { return call_offset() != 42; }
