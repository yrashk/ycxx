// CHECKS: t0-which tag-1 tag-1-2 tag-1-3 tag-1-4 tag-2 tag-3 tag-4 tag-5 tag-6 t-which v-which
#include "../coverage-checks.h"
// δ s3 (#86): overloaded constructors chosen by exact match and by integral promotion over
// integral conversion, and by the number of arguments
// ([over.match.ctor], [over.ics.rank], [conv.prom]).
// EXIT: 0
struct Tag {
  int which;
  Tag() : which(0) {}
  Tag(int) : which(1) {}
  Tag(long) : which(2) {}
  Tag(unsigned) : which(3) {}
  Tag(int*) : which(4) {}
  Tag(int, int) : which(5) {}
  Tag(const char*) : which(6) {}
};

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  int x = 0;
  short s = 1;
  char c = 'c';
  bool b = true;
  long l = 1;
  unsigned u = 1;
  Tag t0;
  checks.fail_if("t0-which", (t0.which != 0) ? true : false);
  checks.fail_if("tag-1", (Tag(x).which != 1) ? true : false);
  checks.fail_if("tag-1-2", (Tag(s).which != 1) ? true : false);  // short promotes to int
  checks.fail_if("tag-1-3", (Tag(c).which != 1) ? true : false);  // char promotes to int
  checks.fail_if("tag-1-4", (Tag(b).which != 1) ? true : false);  // bool promotes to int
  checks.fail_if("tag-2", (Tag(l).which != 2) ? true : false);
  checks.fail_if("tag-3", (Tag(u).which != 3) ? true : false);
  checks.fail_if("tag-4", (Tag(&x).which != 4) ? true : false);
  checks.fail_if("tag-5", (Tag(1, 2).which != 5) ? true : false);
  checks.fail_if("tag-6", (Tag("hi").which != 6) ? true : false);
  Tag t{7L};
  checks.fail_if("t-which", (t.which != 2) ? true : false);
  Tag v = 3u;
  checks.fail_if("v-which", (v.which != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
