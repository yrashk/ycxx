// [class.virtual]/2 and /8. A matching primary-base return cannot hide a second override.
struct ResultBase {};
struct Result : ResultBase {};
struct Other {};

struct Primary {
  virtual ResultBase* result();
};
struct Secondary {
  virtual Other* result();
};
struct Override : Primary, Secondary {
  Result* result() override;  //! error: incompatible return with Secondary::result
};
