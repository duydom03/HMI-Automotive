#include "fotamanager.h"
#include "../common/can_protocol.h"
#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QVersionNumber>
#include <QDebug>

#define HMI_STR_HELPER(x) #x
#define HMI_STR(x) HMI_STR_HELPER(x)
#ifndef HMI_APP_VERSION
#define HMI_APP_VERSION 1.0.0
#endif

FotaManager::FotaManager(CanManager *canManager, QObject *parent)
    : QObject(parent),
      m_can(canManager),
      m_serverUrl(qEnvironmentVariable("FOTA_SERVER_URL",
                                       QStringLiteral("https://github.com/duydom03/HMI-Automotive/releases/latest/download/version.json"))),
      m_currentVersion(QString::fromLatin1(HMI_STR(HMI_APP_VERSION)).remove(QLatin1Char('"')))
{
    if (m_can) {
        connect(m_can, &CanManager::fotaResponseReceived, this, &FotaManager::onCanFotaResponse);
    }

    m_canPaceTimer.setInterval(2); // 2ms pacing prevents MCP2515 SocketCAN ENOBUFS (txqueuelen=10)
    connect(&m_canPaceTimer, &QTimer::timeout, this, &FotaManager::sendNextEsp32Chunk);

    m_canTimeoutTimer.setSingleShot(true);
    m_canTimeoutTimer.setInterval(4000);
    connect(&m_canTimeoutTimer, &QTimer::timeout, this, [this]() {
        if (!m_espFlashing) return;
        m_canPaceTimer.stop();
        if (++m_espRetries <= 3 && !m_espWaitingEnd) {
            qWarning() << "[FOTA] CAN block timeout, retrying block" << m_espBlockIdx;
            sendNextEsp32Block();
        } else {
            QByteArray abortPayload(8, 0);
            abortPayload[0] = FOTA_CMD_ABORT;
            if (m_can) m_can->sendRawFrame(CAN_ID_FOTA_CTRL, abortPayload);
            m_espFlashing = false;
            failUpdate(QStringLiteral("CAN timeout while flashing ESP32 — keeping v%1").arg(m_currentVersion));
        }
    });

    m_pollTimer.setInterval(10000);
    connect(&m_pollTimer, &QTimer::timeout, this, [this]() { checkNow(false); });
    // Manual-trigger by default so the update popup does not interrupt v1 demo;
    // set FOTA_AUTO_POLL=1 to re-enable periodic background polling.
    if (qEnvironmentVariableIntValue("FOTA_AUTO_POLL") == 1) {
        m_pollTimer.start();
        QTimer::singleShot(2500, this, [this]() { checkNow(false); });
    }
}

bool FotaManager::isNewerVersion(const QString &remote, const QString &local)
{
    return QVersionNumber::fromString(remote) > QVersionNumber::fromString(local);
}

void FotaManager::checkNow(bool clearDeclined)
{
    if (m_busy)
        return;
    if (clearDeclined)
        m_declinedVersion.clear();

    const QUrl manifestUrl = m_serverUrl.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)
                                 ? QUrl(m_serverUrl)
                                 : QUrl(m_serverUrl + QStringLiteral("/api/version.json"));
    QNetworkRequest req(manifestUrl);
    // GitHub Releases uses HTTPS 302 redirects to objects.githubusercontent.com
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("HMI-Automotive-FOTA/") + m_currentVersion);
    req.setTransferTimeout(8000);
    QNetworkReply *reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, &FotaManager::onManifestReply);
}

void FotaManager::onManifestReply()
{
    auto *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply) return;
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError)
        return;

    const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
    if (!doc.isObject()) return;

    const QJsonObject root = doc.object();
    const QString ver = root.value(QStringLiteral("version")).toString().trimmed();
    if (ver.isEmpty() || !isNewerVersion(ver, m_currentVersion) || ver == m_declinedVersion)
        return;

    m_availableVersion = ver;
    m_releaseNotes = root.value(QStringLiteral("release_notes")).toString();

    const QJsonObject rpiObj = root.value(QStringLiteral("rpi_app")).toObject();
    m_rpiUrl = rpiObj.value(QStringLiteral("url")).toString();
    m_rpiSha256 = rpiObj.value(QStringLiteral("sha256")).toString().toLower();

    const QJsonObject espObj = root.value(QStringLiteral("esp32_firmware")).toObject();
    m_espUrl = espObj.value(QStringLiteral("url")).toString();
    m_espSha256 = espObj.value(QStringLiteral("sha256")).toString().toLower();

    m_updateReady = true;
    m_progress = 0;
    m_statusText = QStringLiteral("Version v%1 is ready to install").arg(m_availableVersion);
    emit stateChanged();
}

void FotaManager::declineUpdate()
{
    if (m_busy) return;
    m_declinedVersion = m_availableVersion;
    m_updateReady = false;
    m_statusText = QStringLiteral("Skipped — continuing on v%1").arg(m_currentVersion);
    emit stateChanged();
}

void FotaManager::cancelUpdate()
{
    if (!m_busy || m_applyingRpi) return;
    m_cancelled = true;

    if (m_activeReply) {
        m_activeReply->abort();
        m_activeReply = nullptr;
    }
    if (m_espFlashing) {
        m_canPaceTimer.stop();
        m_canTimeoutTimer.stop();
        m_espFlashing = false;
        m_espWaitingEnd = false;
        QByteArray abortPayload(8, 0);
        abortPayload[0] = FOTA_CMD_ABORT;
        if (m_can) m_can->sendRawFrame(CAN_ID_FOTA_CTRL, abortPayload);
    }

    m_busy = false;
    m_updateReady = false;
    m_progress = 0;
    m_declinedVersion = m_availableVersion;
    m_statusText = QStringLiteral("Update cancelled — keeping v%1").arg(m_currentVersion);
    qDebug() << "[FOTA]" << m_statusText;
    emit stateChanged();
}

void FotaManager::startUpdate()
{
    if (m_busy || !m_updateReady) return;
    m_busy = true;
    m_applyingRpi = false;
    m_cancelled = false;
    m_progress = 5;
    m_statusText = QStringLiteral("Downloading update package v%1...").arg(m_availableVersion);
    emit stateChanged();

    const QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/fota");
    QDir().mkpath(tmpDir);

    const QString rpiTarPath = tmpDir + QStringLiteral("/hmi_update.tar.gz");
    const QString espBinPath = tmpDir + QStringLiteral("/esp32_update.bin");

    auto afterRpiDownload = [this, espBinPath, rpiTarPath](bool ok, const QString &err) {
        if (!ok) { failUpdate(err); return; }
        if (!m_espUrl.isEmpty()) {
            m_statusText = QStringLiteral("Downloading ESP32 firmware...");
            emit stateChanged();
            downloadFile(m_espUrl, espBinPath, m_espSha256, 30, 20, [this, espBinPath, rpiTarPath](bool ok2, const QString &err2) {
                if (!ok2) { failUpdate(err2); return; }
                startEsp32CanFlash(espBinPath, rpiTarPath);
            });
        } else {
            applyRpiUpdate(rpiTarPath);
        }
    };

    if (!m_rpiUrl.isEmpty()) {
        downloadFile(m_rpiUrl, rpiTarPath, m_rpiSha256, 5, 25, afterRpiDownload);
    } else {
        afterRpiDownload(true, QString());
    }
}

void FotaManager::downloadFile(const QString &relativeUrl, const QString &destPath,
                               const QString &expectedSha256, int progressStart, int progressSpan,
                               std::function<void(bool, const QString &)> onDone)
{
    const QUrl url = relativeUrl.startsWith(QStringLiteral("http"))
                         ? QUrl(relativeUrl)
                         : QUrl(m_serverUrl + relativeUrl);

    auto *file = new QFile(destPath, this);
    if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file->deleteLater();
        onDone(false, QStringLiteral("Failed to write temporary file: ") + destPath);
        return;
    }

    auto *hasher = new QCryptographicHash(QCryptographicHash::Sha256);
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("HMI-Automotive-FOTA/") + m_currentVersion);
    req.setTransferTimeout(60000);
    QNetworkReply *reply = m_nam.get(req);
    m_activeReply = reply;

    connect(reply, &QNetworkReply::readyRead, this, [this, reply, file, hasher]() {
        if (m_cancelled) return;
        const QByteArray chunk = reply->readAll();
        file->write(chunk);
        hasher->addData(chunk);
    });

    connect(reply, &QNetworkReply::downloadProgress, this, [this, progressStart, progressSpan](qint64 rx, qint64 total) {
        if (m_cancelled) return;
        if (total > 0) {
            m_progress = progressStart + static_cast<int>((rx * progressSpan) / total);
            emit stateChanged();
        }
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply, file, hasher, destPath, expectedSha256, onDone]() {
        if (m_activeReply == reply) m_activeReply = nullptr;
        if (m_cancelled) {
            file->close();
            QFile::remove(destPath);
            delete hasher;
            reply->deleteLater();
            file->deleteLater();
            return;
        }
        const QByteArray rem = reply->readAll();
        if (!rem.isEmpty()) {
            file->write(rem);
            hasher->addData(rem);
        }
        file->close();
        const QString actualSha = QString::fromLatin1(hasher->result().toHex()).toLower();
        delete hasher;
        const bool netOk = (reply->error() == QNetworkReply::NoError);
        const QString netErr = reply->errorString();
        reply->deleteLater();
        file->deleteLater();

        if (!netOk) {
            onDone(false, QStringLiteral("Server download error: ") + netErr);
            return;
        }
        if (!expectedSha256.isEmpty() && actualSha != expectedSha256) {
            onDone(false, QStringLiteral("SHA-256 mismatch — aborted to preserve v%1").arg(m_currentVersion));
            return;
        }
        onDone(true, QString());
    });
}

void FotaManager::startEsp32CanFlash(const QString &binPath, const QString &rpiTarPath)
{
    if (!m_can || !m_can->isConnected()) {
        qDebug() << "[FOTA] CAN not connected; skipping ESP32 flash and proceeding to RPi update.";
        applyRpiUpdate(rpiTarPath);
        return;
    }

    QFile f(binPath);
    if (!f.open(QIODevice::ReadOnly)) {
        failUpdate(QStringLiteral("Failed to read downloaded ESP32 firmware"));
        return;
    }

    m_espBin = f.readAll();
    m_pendingRpiTar = rpiTarPath;
    m_espOffset = 0;
    m_espBlockIdx = 0;
    m_espRetries = 0;
    m_espFullCrc = can_crc32_update(0, reinterpret_cast<const uint8_t *>(m_espBin.constData()), m_espBin.size());
    m_espFlashing = true;
    m_espWaitingEnd = false;

    m_statusText = QStringLiteral("Flashing ESP32 firmware over CAN Bus...");
    m_progress = 50;
    emit stateChanged();

    QByteArray startPayload(8, 0);
    auto *p = reinterpret_cast<uint8_t *>(startPayload.data());
    p[0] = FOTA_CMD_START;
    can_put_u32_le(&p[1], static_cast<uint32_t>(m_espBin.size()));
    m_can->sendRawFrame(CAN_ID_FOTA_CTRL, startPayload);
    m_canTimeoutTimer.start();
}

void FotaManager::sendNextEsp32Block()
{
    if (!m_espFlashing || !m_can) return;

    if (m_espOffset >= m_espBin.size()) {
        m_espWaitingEnd = true;
        QByteArray endPayload(8, 0);
        auto *p = reinterpret_cast<uint8_t *>(endPayload.data());
        p[0] = FOTA_CMD_END;
        can_put_u32_le(&p[1], m_espFullCrc);
        m_can->sendRawFrame(CAN_ID_FOTA_CTRL, endPayload);
        m_canTimeoutTimer.start();
        return;
    }

    m_espBlockLen = qMin(FOTA_BLOCK_SIZE, m_espBin.size() - m_espOffset);
    const auto *blockPtr = reinterpret_cast<const uint8_t *>(m_espBin.constData() + m_espOffset);
    m_espBlockCrc = can_crc32_update(0, blockPtr, m_espBlockLen);
    m_espChunkOffset = 0;
    m_espChunkSeq = 0;
    m_canPaceTimer.start();
}

void FotaManager::sendNextEsp32Chunk()
{
    if (!m_espFlashing || !m_can) {
        m_canPaceTimer.stop();
        return;
    }

    if (m_espChunkOffset < m_espBlockLen) {
        const auto *blockPtr = reinterpret_cast<const uint8_t *>(m_espBin.constData() + m_espOffset);
        const int n = qMin(FOTA_CHUNK_PAYLOAD, m_espBlockLen - m_espChunkOffset);
        QByteArray frame(2 + n, 0);
        auto *fp = reinterpret_cast<uint8_t *>(frame.data());
        can_put_u16_le(&fp[0], m_espChunkSeq);
        memcpy(&fp[2], blockPtr + m_espChunkOffset, n);
        if (!m_can->sendRawFrame(CAN_ID_FOTA_DATA, frame)) {
            return; // TX queue busy, retry this exact chunk on next 2ms tick
        }
        m_espChunkSeq++;
        m_espChunkOffset += n;
        return;
    }

    m_canPaceTimer.stop();
    QByteArray crcPayload(8, 0);
    auto *cp = reinterpret_cast<uint8_t *>(crcPayload.data());
    cp[0] = FOTA_CMD_BLOCK_CRC;
    can_put_u32_le(&cp[1], m_espBlockCrc);
    m_can->sendRawFrame(CAN_ID_FOTA_CTRL, crcPayload);
    m_canTimeoutTimer.start();
}

void FotaManager::onCanFotaResponse(quint8 status, quint16 seq, quint8 errCode)
{
    Q_UNUSED(seq);
    if (!m_espFlashing) return;
    m_canTimeoutTimer.stop();

    if (status == FOTA_RESP_ACK && m_espOffset == 0) {
        sendNextEsp32Block();
    } else if (status == FOTA_RESP_CRC_OK) {
        m_espRetries = 0;
        m_espOffset += qMin(FOTA_BLOCK_SIZE, m_espBin.size() - m_espOffset);
        m_espBlockIdx++;
        m_progress = 50 + static_cast<int>((static_cast<qint64>(m_espOffset) * 35) / qMax(1, m_espBin.size()));
        emit stateChanged();
        sendNextEsp32Block();
    } else if (status == FOTA_RESP_CRC_ERR) {
        if (++m_espRetries <= 3) {
            sendNextEsp32Block();
        } else {
            m_espFlashing = false;
            failUpdate(QStringLiteral("CAN CRC32 failed 3 times — keeping v%1").arg(m_currentVersion));
        }
    } else if (status == FOTA_RESP_REBOOTING) {
        m_espFlashing = false;
        m_progress = 88;
        m_statusText = QStringLiteral("ESP32 updated! Applying Raspberry Pi 3 Cluster update...");
        emit stateChanged();
        applyRpiUpdate(m_pendingRpiTar);
    } else {
        m_espFlashing = false;
        failUpdate(QStringLiteral("ESP32 rejected FOTA (code %1) — keeping v%2").arg(errCode).arg(m_currentVersion));
    }
}

void FotaManager::applyRpiUpdate(const QString &rpiTarPath)
{
    Q_UNUSED(rpiTarPath);
    m_progress = 95;
    emit stateChanged();

#ifdef Q_OS_LINUX
    const QString script = qEnvironmentVariable("FOTA_APPLY_SCRIPT", QStringLiteral("/opt/hmi/apply_rpi_update.sh"));
    if (QFile::exists(script) && !rpiTarPath.isEmpty()) {
        m_applyingRpi = true;
        m_statusText = QStringLiteral("Switching to v%1 and restarting...").arg(m_availableVersion);
        emit stateChanged();
        QProcess::startDetached(QStringLiteral("/bin/bash"), {script, rpiTarPath, m_availableVersion});
        QTimer::singleShot(400, qApp, &QCoreApplication::quit);
        return;
    }
#endif
    m_busy = false;
    m_applyingRpi = false;
    m_updateReady = false;
    m_progress = 100;
    m_statusText = QStringLiteral("Downloaded & verified SHA-256 for v%1!").arg(m_availableVersion);
    emit stateChanged();
}

void FotaManager::failUpdate(const QString &reason)
{
    m_busy = false;
    m_applyingRpi = false;
    m_cancelled = false;
    m_progress = 0;
    m_statusText = reason;
    qWarning() << "[FOTA]" << reason;
    emit stateChanged();
}
