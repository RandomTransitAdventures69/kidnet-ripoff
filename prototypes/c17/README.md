# KidNet C17 GUI prototype

This is a standalone graphical prototype built with C17, Nuklear, GLFW 3,
and OpenGL. It has a colorful clubhouse, lesson shelf, three sample quizzes,
and an in-memory progress screen. It does not replace the Python/Qt app, and
progress resets when the window closes.

## Dependencies

- A C17 compiler and `make`
- GLFW 3 development files
- `pkg-config`
- OpenGL development libraries (provided by macOS or your Linux distribution)

Nuklear is vendored in `vendor/` at commit
`915127a78a8e2695c6afcc3580697b4755a6cc83`; see `vendor/LICENSE.nuklear`.

On macOS with Homebrew:

```sh
brew install glfw pkg-config
```

On Debian or Ubuntu:

```sh
sudo apt install build-essential pkg-config libglfw3-dev libgl1-mesa-dev
```

## Build and run

From the repository root:

```sh
make -C prototypes/c17
make -C prototypes/c17 run
```

Or launch `./prototypes/c17/build/kidnet-gui` after building.

Resize the window down to 800x600 to check the compact layout. Use the
Clubhouse, Lesson shelf, and My progress buttons to navigate; choose an answer
and press **Check my answer** to record a sample attempt.
