// #2670, WebAssembly GNU/Clang declaration attributes: export_name, import_module, import_name, used, visibility, weak, constructor.
// FLAGS: --target=wasm32-unknown-unknown
// XFAIL: gcc GCC selects its target without --target

extern "C" __attribute__((export_name("c_exp_1"))) int c_fn_1() { return 1; }
__attribute__((export_name("c_exp_2"))) extern "C" int c_fn_2() { return 2; }
extern "C" int c_fn_3() __attribute__((export_name("c_exp_3")));
int c_fn_3() { return 3; }

extern "C" [[clang::export_name("c_exp_4")]] int c_fn_4() { return 4; }
[[clang::export_name("cpp_exp_1")]] int cpp_fn_1(int x) { return x + 1; }
[[using clang: export_name("cpp_exp_2")]] int cpp_fn_2(int x) { return x + 2; }
int cpp_fn_3 [[clang::export_name("cpp_exp_3")]] (int x) { return x + 3; }

extern "C" {
__attribute__((export_name("c_exp_5"))) int c_fn_5() { return 5; }
[[clang::export_name("c_exp_6")]] int c_fn_6() { return 6; }
}

// Forward-decl-only and definition-only attribute placement.
extern "C" __attribute__((export_name("fwd_exp"))) int fwd_fn();
extern "C" int fwd_fn() { return 7; }

extern "C" int def_fn();
extern "C" __attribute__((export_name("def_exp"))) int def_fn() { return 8; }

// Internal-linkage export_name is accepted (and ignored for export, matching Clang 23).
static __attribute__((export_name("ignored_static"))) int static_fn() { return 9; }

// Imports with custom module/name (GNU, [[clang::...]], [[using clang: ...]]).
__attribute__((import_module("host_mod"), import_name("host_fn"))) extern "C" int imp_1(int);
extern "C" [[clang::import_module("host_mod"), clang::import_name("host_fn2")]] int imp_2(int);
extern "C" [[using clang: import_module("host_mod"), import_name("host_fn3")]] int imp_3(int);
__attribute__((import_name("env_only"))) extern "C" int imp_4(int);
__attribute__((import_module("mod_only"))) extern "C" int imp_5(int);

// Visibility, used, weak, constructor / constructor(priority).
__attribute__((visibility("default"))) int vis_default() { return 10; }
__attribute__((visibility("hidden"))) int vis_hidden() { return 11; }
[[gnu::visibility("hidden"), clang::export_name("hid_exp")]] int vis_hidden_exported() { return 12; }
[[using gnu: used, visibility("default")]] int used_fn() { return 13; }
__attribute__((used)) int used_var = 14;
[[gnu::used]] int used_var2 = 15;
__attribute__((weak)) extern "C" int weak_undef_fn();
__attribute__((weak)) extern "C" int weak_undef_var;
__attribute__((weak)) extern "C" int weak_def_var = 16;

static __attribute__((constructor)) void ctor_default() {}
static __attribute__((constructor(101))) void ctor_101() {}
[[gnu::constructor(200)]] static void ctor_200() {}
[[using gnu: constructor(300)]] void ctor_300() {}

struct Holder {
  [[gnu::used]] static int member_used() { return 17; }
  [[clang::export_name("member_exp")]] static int member_exp() { return 18; }
  [[using clang: export_name("member_exp_using")]] static int member_exp_using() { return 19; }
  __attribute__((export_name("member_exp_gnu"))) static int member_exp_gnu() { return 20; }
  [[gnu::visibility("hidden")]] static int member_hidden() { return 21; }
  [[gnu::visibility("hidden")]] inline static int member_hidden_inline = 22;
  static int member_hidden_ool(int x);
  static int member_hidden_var_ool;
  [[gnu::constructor(101)]] static void member_ctor() {}
};

[[gnu::visibility("hidden")]] int Holder::member_hidden_ool(int x) { return x + 23; }
[[gnu::visibility("hidden")]] int Holder::member_hidden_var_ool = 24;

int block_tls_counter() {
  thread_local int c = 0;
  return ++c;
}

int use_all(int x) {
  return static_fn() + imp_1(x) + imp_2(x) + imp_3(x) + imp_4(x) + imp_5(x) +
         vis_default() + vis_hidden() + vis_hidden_exported() + used_fn() +
         used_var + used_var2 + weak_def_var + Holder::member_used() + Holder::member_exp() +
         Holder::member_exp_using() + Holder::member_exp_gnu() + Holder::member_hidden() +
         Holder::member_hidden_inline + Holder::member_hidden_ool(x) +
         Holder::member_hidden_var_ool + block_tls_counter();
}
