// Local objects' destructors run at the end of their scope ([stmt.dcl], [class.dtor]).
int log[4];
int count = 0;

struct Noted {
  int id;
  ~Noted() { log[count++] = id; }
};

int pass(int x) { return x; }

int body() {
  Noted a{1};
  {
    Noted b{2};
  }
  Noted c{3};
  return pass(count);
}

int main() {
  if (body() != 1) return 1;
  if (count != 3 || log[0] != 2 || log[1] != 3 || log[2] != 1) return 2;
  return 0;
}
