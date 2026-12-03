// GCC's code throws through this ycxx frame, which destroys its local on the way.
int peer_thrower(int);
extern int destroyed;
struct Witness {
  int id;
  ~Witness() { destroyed = destroyed * 10 + id; }
};
int frames_over_peer(int x) {
  Witness c{3};
  return peer_thrower(x) + 100;
}
