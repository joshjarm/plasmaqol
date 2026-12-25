Name:           plasmaqol
Version:        1.3.0
Release:        1%{?dist}
Summary:        Manage network shares and customize the KDE Plasma desktop

License:        GPL-3.0-or-later
URL:            https://github.com/joshjarm/plasmaqol
Source0:        %{url}/archive/v%{version}/%{name}-%{version}.tar.gz

BuildRequires:  appstream
BuildRequires:  cmake >= 3.24
BuildRequires:  desktop-file-utils
BuildRequires:  extra-cmake-modules >= 6.0
BuildRequires:  gcc-c++
BuildRequires:  ninja-build
BuildRequires:  cmake(Qt6Core) >= 6.6
BuildRequires:  cmake(Qt6DBus)
BuildRequires:  cmake(Qt6Gui)
BuildRequires:  cmake(Qt6Network)
BuildRequires:  cmake(Qt6Qml)
BuildRequires:  cmake(Qt6Quick)
BuildRequires:  cmake(Qt6QuickControls2)
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  cmake(Qt6Xml)
BuildRequires:  cmake(KF6Config)
BuildRequires:  cmake(KF6CoreAddons)
BuildRequires:  cmake(KF6DBusAddons)
BuildRequires:  cmake(KF6DNSSD)
BuildRequires:  cmake(KF6GlobalAccel)
BuildRequires:  cmake(KF6I18n)
BuildRequires:  cmake(KF6IconThemes)
BuildRequires:  cmake(KF6KIO)
BuildRequires:  cmake(KF6Kirigami)
BuildRequires:  cmake(KF6Notifications)
BuildRequires:  cmake(KF6StatusNotifierItem)
BuildRequires:  cmake(KDSoapWSDiscoveryClient)

Requires:       cifs-utils
Requires:       kf6-kirigami
Requires:       kf6-qqc2-desktop-style
Requires:       polkit
Requires:       qt6-qtsvg
Requires:       samba-client
# For NFS and SSHFS shares
Recommends:     fuse-sshfs
Recommends:     nfs-utils

%description
PlasmaQoL is a native KDE Plasma 6 quality-of-life suite built with C++20,
Qt 6, Kirigami, and KDE Frameworks 6. It manages SMB, NFS and SSHFS shares
through systemd mount units and a small polkit helper, and customizes the
overview, snap zones, Alt+Tab, shortcuts, the start menu, title bars, activities
and the monitor that Plasma's remote desktop server shows.

%prep
%autosetup -n %{name}-%{version}

%build
%cmake \
    -DBUILD_TESTING=OFF \
    -DPLASMAQOL_ENABLE_FAKE_ROOT=OFF
%cmake_build

%install
%cmake_install
install -Dm644 packaging/io.github.joshjarm.plasmaqol.policy \
    %{buildroot}%{_datadir}/polkit-1/actions/io.github.joshjarm.plasmaqol.policy
sed -i 's|/usr/local/libexec/plasmaqol/plasmaqol-helper|%{_libexecdir}/plasmaqol/plasmaqol-helper|g' \
    %{buildroot}%{_datadir}/polkit-1/actions/io.github.joshjarm.plasmaqol.policy

# The unit tests need a helper with fake-root support, which must not be packaged. CI runs them.
%check
desktop-file-validate %{buildroot}%{_datadir}/applications/io.github.joshjarm.plasmaqol.desktop
appstreamcli validate --no-net %{buildroot}%{_metainfodir}/io.github.joshjarm.plasmaqol.metainfo.xml

%files
%license LICENSE
%doc README.md docs/architecture.md docs/security-model.md
%{_bindir}/plasmaqol
%{_bindir}/plasmaqol-rdp
%dir %{_libexecdir}/plasmaqol
%{_libexecdir}/plasmaqol/plasmaqol-helper
%{_datadir}/applications/io.github.joshjarm.plasmaqol.desktop
%{_datadir}/icons/hicolor/scalable/apps/io.github.joshjarm.plasmaqol.svg
%{_datadir}/knotifications6/plasmaqol.notifyrc
%{_datadir}/krunner/dbusplugins/plasma-runner-plasmaqol.desktop
%{_datadir}/metainfo/io.github.joshjarm.plasmaqol.metainfo.xml
%{_datadir}/polkit-1/actions/io.github.joshjarm.plasmaqol.policy

%changelog
* Mon Dec 21 2026 Joshua J <130513456+joshjarm@users.noreply.github.com> - 1.3.0-1
- Add the snap zone designer, Easy Snap and Easy Window Resize
- Add custom, in-app and app-specific shortcuts, Kickoff favorites and Start Menu categories
- Keep existing window rules on Plasma 6.8

* Fri Dec 18 2026 Joshua J <130513456+joshjarm@users.noreply.github.com> - 0.1.0-1
- Initial v0.1.0 release with Network Shares module (M0-M6)
