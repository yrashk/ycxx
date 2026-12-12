// [except.handle]: a by-value parameter is a copy of the exception or its converted pointer.
// REQUIRES: linux
// PARITY: #1930

int integer_rethrow() {
  try {
    try {
      throw 31;
    } catch (int local) {
      if (local != 31) return 1;
      local = 47;
      throw;
    }
  } catch (const int original) {
    return original == 31 ? 0 : 2;
  }
  return 3;
}

int pointer_rethrow(char* address) {
  try {
    try {
      throw address;
    } catch (int) {
      return 4;
    } catch (const char* local) {
      if (local != address) return 5;
      local = nullptr;
      throw;
    }
  } catch (const void* original) {
    return original == address ? 0 : 6;
  }
  return 7;
}

int pointer_null() {
  try {
    throw static_cast<int*>(nullptr);
  } catch (const int* local) {
    return local == nullptr ? 0 : 8;
  }
  return 9;
}

int main() {
  char object = 'a';
  if (int result = integer_rethrow()) return result;
  if (int result = pointer_rethrow(&object)) return result;
  if (int result = pointer_rethrow(nullptr)) return result;
  return pointer_null();
}
