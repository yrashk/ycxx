// GCC's side of the unwind programs: it throws through ycxx's frames, destroys its own locals
// when ycxx's exceptions pass, catches them and rethrows one.
int thrower(int);
int frames(int);
int frames_noexcept(int);  // noexcept in ycxx's code: GCC must not see it, or it drops its handler
extern int destroyed;

struct PeerNoted {
  int id;
  ~PeerNoted() { destroyed = destroyed * 10 + id; }
};

int peer_thrower(int x) {
  if (x > 0) throw x + 1000;
  return 0;
}

int peer_frames(int x) {
  PeerNoted n{5};
  return thrower(x) + 100;
}

int peer_catch(int x) {
  try {
    return frames(x);
  } catch (int v) {
    return v + 1;
  }
}

int peer_rethrow(int x) {
  try {
    return frames(x);
  } catch (...) {
    destroyed += 1000;
    throw;
  }
}

int peer_catch_guarded(int x) {
  try {
    return frames_noexcept(x);
  } catch (...) {
    return 42;
  }
}
