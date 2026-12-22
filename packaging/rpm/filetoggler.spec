# Version is injected by packaging/rpm/Makefile via `zfr version`.
# RPM Version cannot contain '-'; use `zfr version -r` (hyphens → '_').
# srcversion is the unsanitized Meson/git version and names the tarball.
%{!?version:%global version 0.0.0}
%{!?srcversion:%global srcversion %{version}}

Name:           filetoggler
Version:        %{version}
Release:        1%{?dist}
Summary:        dual-mode file toggler for quickly enabling/disabling files

License:        AGPL-3.0-or-later
URL:            https://github.com/lenik/filetoggler
Packager:       Lenik <filetoggler@bodz.net>
Source0:        %{name}-%{srcversion}.tar.xz

BuildRequires:  meson
BuildRequires:  ninja-build
BuildRequires:  cmake
BuildRequires:  pkg-config
BuildRequires:  libx11-dev
BuildRequires:  libwayland-dev
BuildRequires:  wayland-protocols
BuildRequires:  libxkbcommon-dev
BuildRequires:  asciidoctor

%description
filetoggler is a dual-mode (GUI/CLI) application for quickly enabling
and disabling files by moving them to a disabled directory.
.
Features:
* Dual mode: GUI (BUI) when no file arguments, CLI otherwise
* Auto-detect TTY: Forces GUI mode when not running in a terminal
* Flexible disabled file storage with custom directory, prefix, suffix
* Bash completion for options, filenames, and disabled file names
* GUI with directory tree, sortable file list, multi-selection
* Keyboard shortcuts and automatic sudo elevation on permission errors

%prep
%setup -q -n %{name}-%{srcversion}

%build
mkdir -p subprojects
ln -sfn /home/github/BUI subprojects/bui
meson setup build \
    --prefix=%{_prefix} \
    --bindir=%{_bindir} \
    --datadir=%{_datadir} \
    --mandir=%{_mandir} \
    --sysconfdir=%{_sysconfdir} \
    --localstatedir=%{_localstatedir} \
    --buildtype=plain
meson compile -C build

%install
meson install -C build --destdir=%{buildroot}

%files
%{_bindir}/filetoggler
%{_bindir}/ft
%{_datadir}/bash-completion/completions/filetoggler
%{_datadir}/bash-completion/completions/ft
%{_mandir}/man1/filetoggler.1*
%{_mandir}/man1/ft.1*
%{_datadir}/doc/filetoggler/

%changelog
* Thu Aug 20 2026 Lenik <filetoggler@bodz.net>
- Align spec with debian/control (Meson, AGPL-3.0-or-later).
- Version comes from `zfr version`, the same method meson.build uses.
