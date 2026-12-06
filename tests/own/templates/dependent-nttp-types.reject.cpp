// [temp.deduct.type]: independent deductions must agree even when they bind a type through a value.
template<long> struct Constant {};

template<class Type, Type Value> void constant_first(Constant<Value>, Type);
template<class Type, Type Value> void type_first(Type, Constant<Value>);

void controls() {
  constant_first(Constant<-19>{}, 0L);
  type_first(0L, Constant<-19>{});
}

void conflict() {
  constant_first(Constant<-19>{}, 0);  //! error
  type_first(0, Constant<-19>{});      //! error
}
