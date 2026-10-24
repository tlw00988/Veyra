# Bundled third-party sources

## zlib 1.3.1

`zlib-1.3.1.tar.gz` is the official upstream release, stored verbatim so the
build never needs to download anything (GitHub is unreachable from some of
the networks this launcher is built on, and zlib.net moved old releases).

- Origin: https://zlib.net/fossils/zlib-1.3.1.tar.gz
  (https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz
  is the same file)
- SHA-256: `9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23`
- License: zlib (see zlib.h / the LICENSE inside the archive)

CMake extracts it into the build directory and links it statically whenever
no system zlib (or vcpkg zlib) is found; see the fallback in the top-level
CMakeLists.txt.
