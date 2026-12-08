template<bool> struct Flag {};

template<bool Nonthrowing>
void pick(void (*)(Flag<Nonthrowing>) noexcept(Nonthrowing));

void throwing(Flag<false>);
void nonthrowing(Flag<true>) noexcept;
void conflict(Flag<true>);

void verify() {
  pick(throwing);
  pick(nonthrowing);
  pick(conflict); //! error
}
