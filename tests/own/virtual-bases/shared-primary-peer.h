struct Root {
  virtual int first() { return 1; }
  virtual int second() { return 2; }
};

struct Left : virtual Root {
  int left = 23;
  int first() override { return left; }
};

struct Right : virtual Root {
  int right;
  Right();
  int second() override { return right; }
};

struct Diamond : Left, Right {};

Diamond* make_diamond();
void destroy_diamond(Diamond*);
int peer_calls(Root&);
