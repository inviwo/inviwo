# inviwo-meta-cli --updateModule option

Added a `--updateModule` option to inviwo-meta-cli.exe it will update a module to use include and src folders.
Move all `.h` file into the `include/<org>/<module>` sub folder and all `.cpp` into the `src ` folder.
except for files under `/ext`, `/tests`, or paths excluded be the given filters.
