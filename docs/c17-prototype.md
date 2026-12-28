# KidNet C17 console prototype

This standalone demo is a small C17 experiment, not a replacement for the
Python/Qt application or its backend. It has a terminal menu, three sample
multiple-choice lessons, and a progress view. Progress is held in memory and
resets when the program exits. It has no external library dependencies.

Build and run from the repository root:

```sh
make -C prototypes/c17
./prototypes/c17/build/kidnet-demo
```

To remove the generated executable:

```sh
make -C prototypes/c17 clean
```
