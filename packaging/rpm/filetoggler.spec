# Version is injected by packaging/rpm/Makefile via `zfr version`.
# RPM Version cannot contain '-'; use `zfr version -r` (hyphens → '_').
# srcversion is the unsanitized Meson/git version and names the tarball.
%{!?version:%global version 0.0.0}
%{!?srcversion:%global srcversion %{version}}

Name:           filetoggler
Version:        %{version}
Release:        1%{?dist}
Summary:        console file toggler for quickly enabling/disabling files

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
BuildRequires:  gettext

%description
filetoggler (alias: ft) is a lightweight command-line utility for quickly
enabling and disabling files by moving them to a disabled directory.

%package gui
Summary:        BUI graphical interface for filetoggler
Requires:       %{name} = %{version}-%{release}

%description gui
filetoggler-gui (alias: ft-gui) provides the BUI graphical interface for
quickly enabling and disabling files. When invoked with file arguments on
the command line, it also toggles files directly without opening the GUI.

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
%{_datadir}/locale/*/LC_MESSAGES/filetoggler.mo

%files gui
%{_bindir}/filetoggler-gui
%{_bindir}/ft-gui
%{_datadir}/bash-completion/completions/filetoggler-gui
%{_datadir}/bash-completion/completions/ft-gui
%{_mandir}/man1/filetoggler-gui.1*
%{_mandir}/man1/ft-gui.1*

%changelog
* Tue Dec 22 2026 Lenik <filetoggler@bodz.net>
- Split filetoggler (console-only) and filetoggler-gui (BUI GUI + CLI).
- Align spec with debian/control (Meson, AGPL-3.0-or-later).
- Version comes from `zfr version`, the same method meson.build uses.
