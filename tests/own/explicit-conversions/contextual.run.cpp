// [conv.general]/4, [over.match.conv]/1.1, [class.conv.fct]/4: each contextual conversion to
// bool is a direct-initialization, so an explicit conversion function to bool is a candidate.
struct Flag {
  int v;
  constexpr explicit operator bool() const noexcept { return v != 0; }
};

int main(int argc, char**) {
  const Flag yes{argc}, no{argc - 1};
  int r = 0;
  if (yes) r += 1;
  if (no) return 1;
  if (!no) r += 2;
  r += yes ? 4 : 100;
  if (yes && !no) r += 8;
  if (no || yes) r += 16;
  int n = 3;
  Flag left{n};
  while (left) left.v -= 1;
  if (left.v != 0) return 2;
  int steps = 0;
  for (Flag f{2}; f; f.v -= 1) ++steps;
  if (steps != 2) return 3;
  do ++steps; while (Flag{0});
  if (steps != 3) return 4;
  return r == 31 ? 0 : 10 + r;
}
