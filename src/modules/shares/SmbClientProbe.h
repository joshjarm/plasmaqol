// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

namespace PlasmaQoL {

struct DiscoveredShareItem {
    QString name;
    QString comment;
    bool isHidden = false;
};

struct SmbProbeResult {
    bool ok = false;
    QString dialect; // e.g. "SMB 3.1.1"
    bool signingOn = false;
    bool signingKnown = false;
    QVector<DiscoveredShareItem> shares;
    QString errorMessage;
    QString ntStatusCode;
};

class SmbClientProbe : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

  public:
    explicit SmbClientProbe(QObject* parent = nullptr);

    bool busy() const { return m_busy; }

    void probeAsync(const QString& server, bool guest, const QString& username, const QString& password,
                    const QString& domain = QString());

    // Pure parser exposed for unit tests
    static SmbProbeResult parseSmbClientOutput(const QString& stdOut, const QString& stdErr, int exitCode);
    static QString humanizeNtStatus(const QString& ntStatus, const QString& fallbackErr);

  Q_SIGNALS:
    void busyChanged();
    void probeFinished(const PlasmaQoL::SmbProbeResult& result);

  private:
    void setBusy(bool busy);

    bool m_busy = false;
};

} // namespace PlasmaQoL
