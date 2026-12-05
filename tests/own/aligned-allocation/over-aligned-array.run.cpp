// [expr.new], [expr.delete]. Over-aligned arrays preserve the element
// alignment after array initialization and release the array with delete[].
// XFAIL: ycxx class alignment greater than 16 and aligned array new are unsupported (#303, #293).
struct alignas(128) Payload { char value; };

int main() {
  Payload* array = new Payload[2]{{'x'}, {'y'}};
  const bool ok = reinterpret_cast<unsigned long>(&array[0]) % 128 == 0
                  && reinterpret_cast<unsigned long>(&array[1]) % 128 == 0
                  && array[0].value == 'x' && array[1].value == 'y';
  delete[] array;
  return ok ? 0 : 1;
}
