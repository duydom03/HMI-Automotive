#ifndef FOTAMANAGER_H
#define FOTAMANAGER_H

#include <QObject>
#include <QPointer>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QFile>
#include <QCryptographicHash>
#include "canmanager.h"

class FotaManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
    Q_PROPERTY(QString availableVersion READ availableVersion NOTIFY stateChanged)
    Q_PROPERTY(QString releaseNotes READ releaseNotes NOTIFY stateChanged)
    Q_PROPERTY(bool updateReady READ updateReady NOTIFY stateChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(bool canCancel READ canCancel NOTIFY stateChanged)
    Q_PROPERTY(int progress READ progress NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)

public:
    explicit FotaManager(CanManager *canManager, QObject *parent = nullptr);

    QString currentVersion() const { return m_currentVersion; }
    QString availableVersion() const { return m_availableVersion; }
    QString releaseNotes() const { return m_releaseNotes; }
    bool updateReady() const { return m_updateReady; }
    bool busy() const { return m_busy; }
    bool canCancel() const { return m_busy && !m_applyingRpi; }
    int progress() const { return m_progress; }
    QString statusText() const { return m_statusText; }

    Q_INVOKABLE void checkNow(bool clearDeclined = false);
    Q_INVOKABLE void startUpdate();
    Q_INVOKABLE void declineUpdate();
    Q_INVOKABLE void cancelUpdate();

signals:
    void stateChanged();

private slots:
    void onManifestReply();
    void onCanFotaResponse(quint8 status, quint16 seq, quint8 errCode);

private:
    static bool isNewerVersion(const QString &remote, const QString &local);
    void downloadFile(const QString &relativeUrl, const QString &destPath,
                      const QString &expectedSha256, int progressStart, int progressSpan,
                      std::function<void(bool, const QString &)> onDone);
    void startEsp32CanFlash(const QString &binPath, const QString &rpiTarPath);
    void sendNextEsp32Block();
    void sendNextEsp32Chunk();
    void applyRpiUpdate(const QString &rpiTarPath);
    void failUpdate(const QString &reason);

    CanManager *m_can = nullptr;
    QNetworkAccessManager m_nam;
    QTimer m_pollTimer;

    QString m_serverUrl;
    QString m_currentVersion;
    QString m_availableVersion;
    QString m_declinedVersion;
    QString m_releaseNotes;

    QString m_rpiUrl;
    QString m_rpiSha256;
    QString m_espUrl;
    QString m_espSha256;

    bool m_updateReady = false;
    bool m_busy = false;
    bool m_applyingRpi = false;
    bool m_cancelled = false;
    int m_progress = 0;
    QString m_statusText;
    QPointer<QNetworkReply> m_activeReply;

    // CAN-OTA sender state
    QByteArray m_espBin;
    QString m_pendingRpiTar;
    int m_espOffset = 0;
    int m_espBlockLen = 0;
    int m_espChunkOffset = 0;
    quint16 m_espChunkSeq = 0;
    quint32 m_espBlockCrc = 0;
    quint16 m_espBlockIdx = 0;
    int m_espRetries = 0;
    quint32 m_espFullCrc = 0;
    bool m_espFlashing = false;
    bool m_espWaitingEnd = false;
    QTimer m_canPaceTimer;
    QTimer m_canTimeoutTimer;
};

#endif // FOTAMANAGER_H
