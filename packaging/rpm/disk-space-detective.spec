Name:           disk-space-detective
Version:        1.0.0
Release:        1%{?dist}
Summary:        Read-only Linux disk-space usage investigator

License:        MIT
URL:            https://github.com/example/disk-space-detective
# This spec expects to be built with `rpmbuild -bb --define "_sourcedir <repo>"`
# against a source tree (or tarball) laid out exactly like the upstream repo,
# i.e. containing CMakeLists.txt, src/, include/, man/, README.md, etc. at
# its top level. See packaging/README.md for exact build invocations.
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.16
BuildRequires:  gcc-c++ >= 10
BuildRequires:  make

%description
disk-space-detective is a command-line utility that investigates
disk-space usage on Linux systems in more depth than du(1). It walks
directory trees, correctly handles filesystem mount boundaries,
symbolic links, hardlinks, and sparse files, detects common
space-wasters (package caches, logs, trash, browser caches, container
storage, old kernels, and more), finds files that have been deleted
but are still held open by a running process, and produces
conservative, human-actionable cleanup recommendations.

The tool is strictly read-only: it never deletes, moves, or modifies
any file, and never changes permissions or the state of any process
or service. It ships no daemon and installs no systemd unit.

%prep
%autosetup -n %{name}-%{version}

%build
%cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo -DDSD_BUILD_TESTS=OFF
%cmake_build

%install
%cmake_install

%files
%license LICENSE
%doc README.md CHANGELOG.md docs/ARCHITECTURE.md
%{_bindir}/disk-space-detective
%{_mandir}/man1/disk-space-detective.1*

%changelog
* Wed Aug 12 2026 disk-space-detective contributors <noreply@example.invalid> - 1.0.0-1
- Initial release. See CHANGELOG.md for full feature list.
