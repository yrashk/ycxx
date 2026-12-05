// The other side of float16-symbols.run.cpp, compiled by the host compiler.
template <class T> int tag();
int over(_Float16*);
int over(float*);
int over(double*);

int from_peer(_Float16*, _Float16**) { return 6; }

int peer() {
  if (tag<_Float16>() != 1 || tag<const _Float16*>() != 2) return 11;
  if (over((_Float16*)nullptr) != 3 || over((float*)nullptr) != 4 || over((double*)nullptr) != 5) return 12;
  return 0;
}
