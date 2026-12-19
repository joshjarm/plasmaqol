// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

namespace PlasmaQoL {

class ReadinessDoctor : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantList checks READ checks NOTIFY checksChanged)
    Q_PROPERTY(int okCount READ okCount NOTIFY checksChanged)
    Q_PROPERTY(int warningCount READ warningCount NOTIFY checksChanged)
    Q_PROPERTY(int errorCount READ errorCount NOTIFY checksChanged)
    Q_PROPERTY(bool isAtomicOs READ isAtomicOs CONSTANT)

  public:
    explicit ReadinessDoctor(QObject* parent = nullptr);

    QVariantList checks() const { return m_checks; }
    int okCount() const { return m_okCount; }
    int warningCount() const { return m_warningCount; }
    int errorCount() const { return m_errorCount; }
    bool isAtomicOs() const { return m_isAtomicOs; }

    Q_INVOKABLE void runChecks();

  Q_SIGNALS:
    void checksChanged();

  private:
    QVariantList m_checks;
    int m_okCount = 0;
    int m_warningCount = 0;
    int m_errorCount = 0;
    bool m_isAtomicOs = false;
};

} // namespace PlasmaQoL
