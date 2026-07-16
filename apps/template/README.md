# app template

Copy this directory to create a new application:

```sh
cp -R apps/template apps/<app>
```

After copying, change at least:

- `APP_NAME` in the `Makefile`.
- The application entry logic in `src/main.c`.
- `APP_LIBS`, listing the libraries the app links against.

List `APP_LIBS` in static-link order: consumers first, dependencies after.
