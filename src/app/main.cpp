// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdlib>
#include <memory>

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QIcon>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExtensionPlugin>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QVariantMap>

#include <KAboutData>
#include <KCoreAddons>
#include <KDBusService>
#include <KIconTheme>
#include <KLocalizedQmlContext>
#include <KLocalizedString>

#include "ModuleRegistry.h"
#include "SettingsStore.h"
#include "SharesModule.h"

Q_IMPORT_QML_PLUGIN(io_github_joshjarm_plasmaqol_sharesPlugin)

int main(int argc, char* argv[]) {
    KIconTheme::initTheme();

    QApplication app(argc, argv);
    KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol"));

    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    }

    KAboutData aboutData(QStringLiteral("plasmaqol"), i18n("PlasmaQoL"), QStringLiteral("0.1.0"),
                         i18n("Quality-of-life suite for KDE Plasma 6"), KAboutLicense::GPL_V3, i18n("© 2026 Joshua J"),
                         i18n("Built for KDE Plasma 6 on Bazzite (Fedora Atomic). Module #1: Network Shares."),
                         QStringLiteral("https://github.com/joshjarm/plasmaqol-smb-manager"),
                         QStringLiteral("https://github.com/joshjarm/plasmaqol-smb-manager/issues"));
    aboutData.setOrganizationDomain(QByteArrayLiteral("joshjarm.github.io"));
    aboutData.setDesktopFileName(QStringLiteral("io.github.joshjarm.plasmaqol"));
    KAboutData::setApplicationData(aboutData);

    QIcon::setFallbackThemeName(QStringLiteral("breeze"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/qt/qml/io/github/joshjarm/plasmaqol/icons/"
                                                     "io.github.joshjarm.plasmaqol.svg")));

    QCommandLineParser parser;
    const QCommandLineOption sectionOpt(QStringLiteral("section"),
                                        i18n("Initial section to open (shares, settings, about, or module id)."),
                                        QStringLiteral("id"), QStringLiteral("shares"));
    const QCommandLineOption screenshotOpt(QStringLiteral("screenshot"),
                                           i18n("Render the window, save a PNG screenshot to PATH, and exit."),
                                           QStringLiteral("path"));
    parser.addOption(sectionOpt);
    parser.addOption(screenshotOpt);
    aboutData.setupCommandLine(&parser);
    parser.process(app);
    aboutData.processCommandLine(&parser);

    const QString initialSection = parser.value(sectionOpt);
    const QString screenshotPath = parser.value(screenshotOpt);

    std::unique_ptr<KDBusService> service;
    if (screenshotPath.isEmpty()) {
        service = std::make_unique<KDBusService>(KDBusService::Unique);
    }

    PlasmaQoL::ModuleRegistry moduleRegistry;
    moduleRegistry.registerDefaultModules();

    PlasmaQoL::SettingsStore settingsStore;

    PlasmaQoL::MountMonitorConfig monitorConfig;
#ifdef PLASMAQOL_ENABLE_FAKE_ROOT
    if (!qEnvironmentVariableIsEmpty("PLASMAQOL_SHARES_DIR")) {
        monitorConfig.sharesDir = qEnvironmentVariable("PLASMAQOL_SHARES_DIR");
        monitorConfig.useSystemdDbus = false;
        monitorConfig.watchMountInfo = false;
        monitorConfig.probeReachability = false;
    }
    if (!qEnvironmentVariableIsEmpty("PLASMAQOL_FSTAB_PATH")) {
        monitorConfig.fstabPath = qEnvironmentVariable("PLASMAQOL_FSTAB_PATH");
    }
    if (!qEnvironmentVariableIsEmpty("PLASMAQOL_MOUNTINFO_PATH")) {
        monitorConfig.mountInfoPath = qEnvironmentVariable("PLASMAQOL_MOUNTINFO_PATH");
    }
#endif

    PlasmaQoL::SharesModule sharesModule(&moduleRegistry, &settingsStore, monitorConfig);

    const QVariantMap aboutInfo{
        {QStringLiteral("name"), aboutData.displayName()},
        {QStringLiteral("version"), aboutData.version()},
        {QStringLiteral("shortDescription"), aboutData.shortDescription()},
        {QStringLiteral("otherText"), aboutData.otherText()},
        {QStringLiteral("license"), i18n("GNU General Public License v3.0 or later (GPL-3.0-or-later)")},
        {QStringLiteral("homepage"), aboutData.homepage()},
        {QStringLiteral("bugAddress"), aboutData.bugAddress()},
        {QStringLiteral("qtVersion"), QString::fromLatin1(qVersion())},
        {QStringLiteral("kfVersion"), KCoreAddons::versionString()},
    };

    QQmlApplicationEngine engine;
    KLocalization::setupLocalizedContext(&engine);
    engine.rootContext()->setContextProperty(QStringLiteral("moduleRegistry"), &moduleRegistry);
    engine.rootContext()->setContextProperty(QStringLiteral("settingsStore"), &settingsStore);
    engine.rootContext()->setContextProperty(QStringLiteral("sharesModule"), &sharesModule);
    engine.rootContext()->setContextProperty(QStringLiteral("aboutInfo"), aboutInfo);
    engine.rootContext()->setContextProperty(QStringLiteral("initialSection"), initialSection);

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(EXIT_FAILURE); },
        Qt::QueuedConnection);

    engine.loadFromModule(QStringLiteral("io.github.joshjarm.plasmaqol"), QStringLiteral("Main"));

    if (!engine.rootObjects().isEmpty()) {
        if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst())) {
            if (service) {
                QObject::connect(service.get(), &KDBusService::activateRequested, window, [window] {
                    window->show();
                    window->raise();
                    window->requestActivate();
                });
            }

            if (!screenshotPath.isEmpty()) {
                QTimer::singleShot(350, window, [window, screenshotPath] {
                    const QImage img = window->grabWindow();
                    const bool saved = !img.isNull() && img.save(screenshotPath);
                    QCoreApplication::exit(saved ? EXIT_SUCCESS : EXIT_FAILURE);
                });
            }
        }
    }

    return QApplication::exec();
}
