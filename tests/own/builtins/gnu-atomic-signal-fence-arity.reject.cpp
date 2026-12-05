// GNU __atomic_signal_fence takes exactly one argument, the memory order (docs/EXTENSIONS.md).
void f() {
  __atomic_signal_fence(); //! error
  __atomic_signal_fence(__ATOMIC_SEQ_CST, 1); //! error
}
