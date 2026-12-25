// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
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

#include "ActivitiesModule.h"
#include "AutostartManager.h"
#include "DesktopGridModule.h"
#include "KRunnerProvider.h"
#include "ModuleRegistry.h"
#include "ReadinessDoctor.h"
#include "RemoteDesktopModule.h"
#include "SettingsStore.h"
#include "SharesModule.h"
#include "ShortcutsModule.h"
#include "StartMenuModule.h"
#include "SuiteBundleManager.h"
#include "TerminalKeysModule.h"
#include "TitleBarsModule.h"
#include "TrayManager.h"
#include "WidgetsModule.h"

Q_IMPORT_QML_PLUGIN(io_github_joshjarm_plasmaqol_sharesPlugin)
Q_IMPORT_QML_PLUGIN(io_github_joshjarm_plasmaqol_desktopgridPlugin)
Q_IMPORT_QML_PLUGIN(io_github_joshjarm_plasmaqol_shortcutsPlugin)
Q_IMPORT_QML_PLUGIN(io_github_joshjarm_plasmaqol_startmenuPlugin)
Q_IMPORT_QML_PLUGIN(io_github_joshjarm_plasmaqol_titlebarsPlugin)
Q_IMPORT_QML_PLUGIN(io_github_joshjarm_plasmaqol_terminalkeysPlugin)
Q_IMPORT_QML_PLUGIN(io_github_joshjarm_plasmaqol_widgetsPlugin)
Q_IMPORT_QML_PLUGIN(io_github_joshjarm_plasmaqol_remotedesktopPlugin)
Q_IMPORT_QML_PLUGIN(io_github_joshjarm_plasmaqol_activitiesPlugin)

int main(int argc, char* argv[]) {
    KIconTheme::initTheme();

    QApplication app(argc, argv);
    KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol"));

    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    }

    KAboutData aboutData(QStringLiteral("plasmaqol"), i18n("PlasmaQoL"), QStringLiteral(PLASMAQOL_VERSION),
                         i18n("Quality-of-life suite for KDE Plasma 6"), KAboutLicense::GPL_V3, i18n("© 2026 Joshua J"),
                         i18n("Built for KDE Plasma 6 on Bazzite (Fedora Atomic)."),
                         QStringLiteral("https://github.com/joshjarm/plasmaqol"),
                         QStringLiteral("https://github.com/joshjarm/plasmaqol/issues"));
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
    const QCommandLineOption minimizedOpt(QStringLiteral("minimized"),
                                          i18n("Start minimized to the system tray without showing the main window."));
    const QCommandLineOption exportBundleOpt(QStringLiteral("export-bundle"),
                                             i18n("Export a snapshot of all modules to PATH and exit."),
                                             QStringLiteral("path"));
    const QCommandLineOption importBundleOpt(
        QStringLiteral("import-bundle"), i18n("Restore user-space modules from a snapshot bundle at PATH and exit."),
        QStringLiteral("path"));
    parser.addOption(sectionOpt);
    parser.addOption(screenshotOpt);
    parser.addOption(minimizedOpt);
    parser.addOption(exportBundleOpt);
    parser.addOption(importBundleOpt);
    aboutData.setupCommandLine(&parser);
    parser.process(app);
    aboutData.processCommandLine(&parser);

    const QString screenshotPath = parser.value(screenshotOpt);
    const QString exportBundlePath = parser.value(exportBundleOpt);
    const QString importBundlePath = parser.value(importBundleOpt);
    const bool cliBundleMode = !exportBundlePath.isEmpty() || !importBundlePath.isEmpty();
    const bool startMinimized = parser.isSet(minimizedOpt) && screenshotPath.isEmpty() && !cliBundleMode;

    std::unique_ptr<KDBusService> service;
    if (screenshotPath.isEmpty() && !cliBundleMode) {
        service = std::make_unique<KDBusService>(KDBusService::Unique);
    }

    PlasmaQoL::ModuleRegistry moduleRegistry;
    moduleRegistry.registerDefaultModules();
    const auto knownSection = [&moduleRegistry](const QString& id) {
        const bool known =
            moduleRegistry.indexOf(id) >= 0 || id == QLatin1StringView("settings") || id == QLatin1StringView("about");
        return known ? id : QStringLiteral("shares");
    };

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
    PlasmaQoL::DesktopGridModule desktopGridModule(&moduleRegistry);
    PlasmaQoL::ShortcutsModule shortcutsModule(&moduleRegistry);
    PlasmaQoL::StartMenuModule startMenuModule(&moduleRegistry);
    PlasmaQoL::TitleBarsModule titleBarsModule(&moduleRegistry);
    PlasmaQoL::TerminalKeysModule terminalKeysModule(&moduleRegistry);
    PlasmaQoL::WidgetsModule widgetsModule(&moduleRegistry);
    PlasmaQoL::RemoteDesktopModule remoteDesktopModule;
    PlasmaQoL::ActivitiesModule activitiesModule(&moduleRegistry);
    const PlasmaQoL::SuiteModules allModules{
        .shares = &sharesModule,
        .desktopGrid = &desktopGridModule,
        .shortcuts = &shortcutsModule,
        .startMenu = &startMenuModule,
        .titleBars = &titleBarsModule,
        .terminalKeys = &terminalKeysModule,
        .widgets = &widgetsModule,
        .remoteDesktop = &remoteDesktopModule,
        .activities = &activitiesModule,
    };
    PlasmaQoL::SuiteBundleManager suiteBundleManager(allModules);

    if (cliBundleMode) {
        if (!exportBundlePath.isEmpty()) {
            const QVariantMap res = suiteBundleManager.exportBundleToFile(exportBundlePath);
            if (!res.value(QStringLiteral("ok")).toBool()) {
                std::fprintf(stderr, "Export failed: %s\n", qPrintable(res.value(QStringLiteral("error")).toString()));
                return EXIT_FAILURE;
            }
            std::printf("Exported %d modules to %s\n", res.value(QStringLiteral("moduleCount")).toInt(),
                        qPrintable(res.value(QStringLiteral("path")).toString()));
            return EXIT_SUCCESS;
        }
        const QVariantMap res = suiteBundleManager.importBundleFromFile(importBundlePath);
        if (!res.value(QStringLiteral("ok")).toBool()) {
            std::fprintf(stderr, "Import failed: %s\n",
                         qPrintable(res.value(QStringLiteral("errors")).toStringList().join(QStringLiteral("; "))));
            return EXIT_FAILURE;
        }
        std::printf("Restored %d module(s): %s\n", res.value(QStringLiteral("restoredModules")).toInt(),
                    qPrintable(res.value(QStringLiteral("restoredNames")).toStringList().join(QStringLiteral(", "))));
        const int skipped = res.value(QStringLiteral("skipped")).toInt();
        if (skipped > 0) {
            std::printf("Note: %d item(s) were skipped, for example because their application is not installed.\n",
                        skipped);
        }
        if (res.value(QStringLiteral("commands")).toInt() > 0) {
            std::printf("Note: restored custom commands respond to their keys after the next login.\n");
        }
        const int sharesInBundle = res.value(QStringLiteral("sharesInBundle")).toInt();
        if (sharesInBundle > 0) {
            std::printf("Note: %d network share(s) in this snapshot require interactive password entry in the GUI.\n",
                        sharesInBundle);
        }
        return EXIT_SUCCESS;
    }

    // Sync ~/.config/autostart desktop entry only when user toggles Start at login.
    QObject::connect(&settingsStore, &PlasmaQoL::SettingsStore::startAtLoginChanged, &app, [&settingsStore] {
        PlasmaQoL::AutostartManager::syncStartAtLogin(settingsStore.startAtLogin(),
                                                      QCoreApplication::applicationFilePath());
    });

    std::unique_ptr<PlasmaQoL::TrayManager> trayManager;
    std::unique_ptr<PlasmaQoL::KRunnerProvider> krunnerProvider;
    if (screenshotPath.isEmpty()) {
        trayManager = std::make_unique<PlasmaQoL::TrayManager>(allModules, &settingsStore);
        krunnerProvider = std::make_unique<PlasmaQoL::KRunnerProvider>(allModules);
        krunnerProvider->registerOnSessionBus();
        QApplication::setQuitOnLastWindowClosed(!settingsStore.trayEnabled());
        QObject::connect(&settingsStore, &PlasmaQoL::SettingsStore::trayEnabledChanged, &app,
                         [&settingsStore] { QApplication::setQuitOnLastWindowClosed(!settingsStore.trayEnabled()); });
    }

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
    engine.rootContext()->setContextProperty(QStringLiteral("desktopGridModule"), &desktopGridModule);
    engine.rootContext()->setContextProperty(QStringLiteral("shortcutsModule"), &shortcutsModule);
    engine.rootContext()->setContextProperty(QStringLiteral("startMenuModule"), &startMenuModule);
    engine.rootContext()->setContextProperty(QStringLiteral("titleBarsModule"), &titleBarsModule);
    engine.rootContext()->setContextProperty(QStringLiteral("terminalKeysModule"), &terminalKeysModule);
    engine.rootContext()->setContextProperty(QStringLiteral("widgetsModule"), &widgetsModule);
    engine.rootContext()->setContextProperty(QStringLiteral("remoteDesktopModule"), &remoteDesktopModule);
    engine.rootContext()->setContextProperty(QStringLiteral("activitiesModule"), &activitiesModule);
    PlasmaQoL::ReadinessDoctor readinessDoctor;
    engine.rootContext()->setContextProperty(QStringLiteral("suiteBundleManager"), &suiteBundleManager);
    engine.rootContext()->setContextProperty(QStringLiteral("readinessDoctor"), &readinessDoctor);
    engine.rootContext()->setContextProperty(QStringLiteral("aboutInfo"), aboutInfo);
    engine.rootContext()->setContextProperty(QStringLiteral("initialSection"), knownSection(parser.value(sectionOpt)));
    engine.rootContext()->setContextProperty(QStringLiteral("startMinimized"), startMinimized);
    engine.rootContext()->setContextProperty(QStringLiteral("screenshotMode"), !screenshotPath.isEmpty());

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(EXIT_FAILURE); },
        Qt::QueuedConnection);

    engine.loadFromModule(QStringLiteral("io.github.joshjarm.plasmaqol"), QStringLiteral("Main"));

    if (!engine.rootObjects().isEmpty()) {
        if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst())) {
            auto revealWindow = [window] {
                window->show();
                window->raise();
                window->requestActivate();
            };

            if (service) {
                // PlasmaQoL was started again, for example with "--section shortcuts" by the launcher widget.
                QObject::connect(service.get(), &KDBusService::activateRequested, window,
                                 [&parser, &sectionOpt, &minimizedOpt, knownSection, window,
                                  revealWindow](const QStringList& arguments, const QString& /*workingDirectory*/) {
                                     const bool parsed = !arguments.isEmpty() && parser.parse(arguments);
                                     if (parsed && parser.isSet(sectionOpt)) {
                                         window->setProperty("currentSection", knownSection(parser.value(sectionOpt)));
                                     }
                                     if (!parsed || !parser.isSet(minimizedOpt)) {
                                         revealWindow();
                                     }
                                 });
            }
            QObject::connect(&sharesModule, &PlasmaQoL::SharesModule::openShareDetailsRequested, window,
                             [window, revealWindow](const QString& /*shareId*/) {
                                 window->setProperty("currentSection", QStringLiteral("shares"));
                                 revealWindow();
                             });
            if (krunnerProvider) {
                QObject::connect(krunnerProvider.get(), &PlasmaQoL::KRunnerProvider::openSectionRequested, window,
                                 [window, revealWindow, knownSection](const QString& sectionId) {
                                     window->setProperty("currentSection", knownSection(sectionId));
                                     revealWindow();
                                 });
            }
            if (trayManager) {
                QObject::connect(trayManager.get(), &PlasmaQoL::TrayManager::openWindowRequested, window, revealWindow);
                QObject::connect(trayManager.get(), &PlasmaQoL::TrayManager::openShareDetailsRequested, window,
                                 [window, &sharesModule, revealWindow](const QString& shareId) {
                                     window->setProperty("currentSection", QStringLiteral("shares"));
                                     sharesModule.setActiveDetailsShareId(shareId);
                                     revealWindow();
                                 });
                QObject::connect(trayManager.get(), &PlasmaQoL::TrayManager::quitRequested, &app,
                                 &QCoreApplication::quit);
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
