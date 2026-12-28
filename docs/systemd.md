# Run the frontend as a user service

The included unit serves the existing static frontend with Python's standard-library HTTP server. It binds to `127.0.0.1:8000` and does not expose the page to other machines. This serves the frontend only; it does not start the SQLite backend or provide REST API endpoints. The UI remains in its mock-data mode unless a compatible backend API is separately provided.

## Run manually

From the repository root:

```sh
cd frontend
python3 -m http.server 8000 --bind 127.0.0.1
```

Open `http://127.0.0.1:8000`. Stop the server with Ctrl-C.

## Optional systemd user service

The example unit is `deploy/systemd/you-support-sotoa.service.example`. It is not installed, enabled, or started automatically. To opt in on Linux:

1. Copy it to `~/.config/systemd/user/you-support-sotoa.service`.
2. Edit `WorkingDirectory` to the absolute path of this repository's `frontend` directory.
3. Run:

```sh
systemctl --user daemon-reload
systemctl --user start you-support-sotoa.service
```

To start it automatically when your user session starts, enable it explicitly:

```sh
systemctl --user enable you-support-sotoa.service
```

Stop and disable it with `systemctl --user stop you-support-sotoa.service` and `systemctl --user disable you-support-sotoa.service`.

## Test isolation

The unit tests use temporary directories and disposable SQLite databases. They do not start HTTP servers, access systemd, install or enable services, create startup entries, or write to the default application data directory.
