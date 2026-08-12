# Packaging

This directory contains packaging metadata for building native Debian
(`.deb`) and RPM (`.rpm`) packages of `disk-space-detective`. Both
packages install exactly two files:

- `/usr/bin/disk-space-detective` (or the platform's equivalent
  `${CMAKE_INSTALL_BINDIR}`)
- `/usr/share/man/man1/disk-space-detective.1` (or the platform's
  equivalent `${CMAKE_INSTALL_MANDIR}/man1/`)

No daemon, no systemd unit, and no configuration files are installed by
either package, consistent with the project's design (a plain,
read-only CLI tool).

## Building the Debian package

Standard Debian tooling (`dpkg-buildpackage`, `debuild`, etc.) expects
packaging metadata at `debian/` directly under the source tree root,
not nested under `packaging/`. From a clean checkout:

```sh
cp -r packaging/debian ./debian
dpkg-buildpackage -us -uc -b
```

This produces a `disk-space-detective_1.0.0-1_<arch>.deb` in the parent
directory. `debian/rules` disables the test suite during the package
build (`-DDSD_BUILD_TESTS=OFF`) since the tests require unprivileged
user/mount namespaces and a real filesystem, which is not guaranteed to
be available or appropriate inside every build environment (e.g. some
CI/build-service sandboxes restrict `unshare`); run `ctest` separately
during development instead (see README.md's "Development and testing"
section).

Required build tools: `dpkg-dev`, `debhelper` (>= 13), `cmake`,
`g++`.

## Building the RPM package

Standard RPM tooling expects a source tarball named
`disk-space-detective-<version>.tar.gz` whose single top-level
directory is `disk-space-detective-<version>/` and contains the full
project tree (this `CMakeLists.txt`, `src/`, `include/`, `man/`,
`README.md`, etc.):

```sh
VERSION=1.0.0
git archive --prefix="disk-space-detective-${VERSION}/" -o "disk-space-detective-${VERSION}.tar.gz" HEAD
rpmbuild -ta "disk-space-detective-${VERSION}.tar.gz" \
  --define "_specdir packaging/rpm" \
  -bb packaging/rpm/disk-space-detective.spec
```

(Exact `rpmbuild` invocation conventions vary by distribution; on
Fedora/RHEL-family systems, placing the tarball in `~/rpmbuild/SOURCES/`
and the spec file in `~/rpmbuild/SPECS/` before running `rpmbuild -bb
disk-space-detective.spec` is the more common workflow.)

Required build tools: `rpm-build`, `cmake`, `gcc-c++`, `make`. The
spec's `%cmake` / `%cmake_build` / `%cmake_install` macros are provided
by the `cmake` package on Fedora/RHEL/openSUSE and their macro
definitions ship there by default; a bare Debian/Ubuntu `rpm` package
does not include them, so building this spec end-to-end requires an
actual Fedora/RHEL/openSUSE build environment (or `mock`), not just any
system with `rpmbuild` installed. The spec's syntax and `%files`
manifest can still be sanity-checked anywhere with `rpmspec --parse
disk-space-detective.spec`.

## Verifying package contents without installing

After building either package, you can inspect exactly what it would
install without actually installing it:

```sh
# Debian
dpkg-deb -c ../disk-space-detective_1.0.0-1_*.deb

# RPM
rpm -qlp disk-space-detective-1.0.0-1.*.rpm
```

Both should list only the binary, the man page, and standard
documentation/license files (`README.md`, `CHANGELOG.md`,
`docs/ARCHITECTURE.md`, `LICENSE`) — no systemd units, no `/etc` config
files, no daemons.
