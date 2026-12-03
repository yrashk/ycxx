// Exceptions between ycxx's and GCC's code: ycxx's handlers for GCC's exceptions and for ycxx's
// through GCC's frames, and GCC's handlers for ycxx's, including a rethrow ([except.throw]/3).
int frames_over_peer(int);
int peer_frames(int);
int peer_catch(int);
int peer_rethrow(int);
extern int destroyed;

int catch_peer_throw(int x) {
  try {
    return frames_over_peer(x);
  } catch (int v) {
    return v;
  }
}

int catch_through_peer(int x) {
  try {
    return peer_frames(x);
  } catch (int v) {
    return v;
  }
}

int catch_rethrown(int x) {
  try {
    return peer_rethrow(x);
  } catch (int v) {
    return v;
  }
}

int main() {
  if (catch_peer_throw(4) != 1004 || destroyed != 3) return 1;
  destroyed = 0;
  if (catch_through_peer(6) != 6 || destroyed != 5) return 2;
  destroyed = 0;
  if (peer_catch(8) != 9 || destroyed != 21) return 3;
  destroyed = 0;
  if (catch_rethrown(2) != 2 || destroyed != 1021) return 4;
  destroyed = 0;
  if (catch_peer_throw(0) != 100 || catch_through_peer(0) != 100 || peer_catch(0) != 100 || destroyed != 3521) return 5;
  return 0;
}
