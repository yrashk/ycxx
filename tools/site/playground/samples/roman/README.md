# roman: a library and a program

`build.ycxx` declares two targets: the library `roman` (`lib/roman.cpp`, with its header in
`include/`, which it exports to whoever depends on it) and the executable `app`, which depends on
it.

```sh
ycxx show --targets                  # what the workspace declares
ycxx build app && .ycxx/out/app XIV MMMCMXCIX IIII
ycxx show app                        # the resolved plan: sources, include directories, the library
```

Watch it rebuild: in one terminal run

```sh
ycxx build app --watch --trace-engine=interactive
```

and in another edit `lib/roman.cpp` (try a lowercase numeral in `letter_value`) and save. Only the
library's changed function is compiled again before the link; `src/main.cpp` is reused.

The same sources with GCC:

```sh
g++ -std=c++26 -Iinclude lib/roman.cpp src/main.cpp -o app-gcc && ./app-gcc XIV
```
