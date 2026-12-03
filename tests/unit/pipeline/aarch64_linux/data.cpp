// Static data of every size and alignment, read and written through each load and store width,
// and pointers in initialized data.
struct Record {
  char c;
  short s;
  int i;
  long l;
  double d;
  float f;
};

Record record = {'x', -300, 70000, -5000000000L, 2.5, 0.25f};
const Record constant = {'y', 12, 34, 56, 7.5, 8.5f};
Record* record_pointer = &record;
const Record* const constant_pointer = &constant;
int numbers[] = {1, 2, 3, 4, 5, 6, 7, 8};
int* const middle = &numbers[4];
long zeros[64];
unsigned char bytes[3] = {0xfe, 0x7f, 0x01};
const char text[] = "freestanding";
const char* text_pointer = text + 4;
__int128 wide = (__int128{1} << 100) + 7;

int sum(const int* p, int n) {
  int s = 0;
  for (int i = 0; i < n; ++i) s += p[i];
  return s;
}

int main() {
  if (record.c != 'x' || record.s != -300 || record.i != 70000 || record.l != -5000000000L) return 1;
  if (record.d != 2.5 || record.f != 0.25f) return 2;
  record_pointer->s = 9;
  record.l += 1;
  if (record.s != 9 || record.l != -4999999999L) return 3;
  if (constant_pointer->i != 34 || constant.d != 7.5 || constant.f != 8.5f) return 4;
  if (sum(numbers, 8) != 36 || *middle != 5 || middle[3] != 8) return 5;
  for (long z : zeros)
    if (z != 0) return 6;
  zeros[63] = 11;
  if (zeros[63] != 11) return 7;
  if (bytes[0] != 0xfe || bytes[1] != 0x7f || bytes[2] != 1) return 8;
  if (text_pointer[0] != 's' || text[11] != 'g' || text[12] != 0) return 9;
  if (static_cast<long>(wide >> 100) != 1 || static_cast<long>(wide & 0xff) != 7) return 10;
  wide += 1;
  if (static_cast<long>(wide & 0xff) != 8) return 11;
  return 0;
}
