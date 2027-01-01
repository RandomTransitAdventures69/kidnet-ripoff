# Linux desktop run note

KidNet is a native desktop application (GTK 4). There is no web server to run for normal use.

## Run manually

From the repository root:

```sh
make
./build/kidnet --windowed
```

Use `./build/kidnet` for the default full-screen mode.

## Optional desktop autostart

If you want KidNet to start automatically on a Linux desktop session, use your desktop environment's autostart settings or a user-level desktop entry. A systemd user service is not required for normal desktop GUI use.

The old web-frontend static-server example is no longer applicable to the native C app.
