struct Root {
  virtual int first();
  virtual int second();
};

struct Left : virtual Root {
  int left = 23;
  int first() override;
};

struct Right : virtual Root {
  int right;
  Right();
  int second() override;
};

struct Diamond : Left, Right {};

Diamond* make_diamond();
void destroy_diamond(Diamond*);
int peer_calls(Root&);
