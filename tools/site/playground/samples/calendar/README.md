# calendar: a workspace

`build.ycxx` declares three libraries and two programs:

| Target | Kind | Uses |
| --- | --- | --- |
| `date` | library | days since 1970, weekdays |
| `easter` | library | `date` |
| `workdays` | library | `date`, `easter` |
| `app` | program | `workdays`; its sources are a glob of `app/` without the tests |
| `tests` | program | `workdays`; its exit status is the number of failed checks |

Each library exports its `include/` directory to the targets that depend on it, also
transitively: `app` reaches `date.h` through `workdays`.

```sh
ycxx show --targets
ycxx build tests && .ycxx/out/tests; echo "$? failed"
ycxx build app && .ycxx/out/app 2027; echo "Easter 2027: day $? from the end of February"
ycxx show app                               # sources, the glob, include directories, libraries
ycxx show app --format=html > plan.html     # the same as a page with the dependency graph
```

`ycxx build` links freestanding programs for now, without the C library, so the programs answer
with their exit status.

Watch it rebuild: in one terminal run

```sh
ycxx build tests --watch --trace-engine=interactive
```

and in another, edit a library and save. A change to `easter/easter.cpp` compiles that one
function again and links `tests`; a change to the header `date/include/date.h` reaches every
source that includes it, and nothing else.

The same sources with GCC:

```sh
g++ -std=c++26 -Idate/include -Ieaster/include -Iworkdays/include \
  date/date.cpp easter/easter.cpp workdays/workdays.cpp app/calendar_test.cpp -o tests-gcc
./tests-gcc; echo "$? failed"
```
