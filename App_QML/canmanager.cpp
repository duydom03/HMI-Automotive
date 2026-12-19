#include "canmanager.h"
#include "../common/can_protocol.h"
#include <QCanBus>
#include <QCanBusFrame>
#include <QDebug>

CanManager::CanManager(QObject *parent) : QObject(parent)
{
    const QString iface = qEnvironmentVariable("CAN_INTERFACE", QStringLiteral("can0"));
    connectCan(iface);
}

CanManager::~CanManager()
{
    if (m_canDevice) {
        m_canDevice->disconnectDevice();
        delete m_canDevice;
        m_canDevice = nullptr;
    }
}

bool CanManager::isConnected() const
{
    return m_canDevice && m_canDevice->state() == QCanBusDevice::ConnectedState;
}

void CanManager::connectCan(const QString &interfaceName)
{
    if (!QCanBus::instance()->plugins().contains(QStringLiteral("socketcan"))) {
        qDebug() << "[CAN] socketcan plugin unavailable on this platform; running in UI-only mode.";
        return;
    }

    QString errorString;
    m_canDevice = QCanBus::instance()->createDevice(QStringLiteral("socketcan"), interfaceName, &errorString);
    if (!m_canDevice) {
        qWarning() << "[CAN] Failed to create socketcan device:" << errorString;
        return;
    }

    connect(m_canDevice, &QCanBusDevice::framesReceived, this, &CanManager::processReceivedFrames);
    connect(m_canDevice, &QCanBusDevice::errorOccurred, this, &CanManager::handleError);

    if (!m_canDevice->connectDevice()) {
        qWarning() << "[CAN] Failed to connect" << interfaceName << ":" << m_canDevice->errorString();
        delete m_canDevice;
        m_canDevice = nullptr;
        return;
    }

    qDebug() << "[CAN] Connected to" << interfaceName << "@ 500 kbps";
    emit connectedChanged();
}

bool CanManager::sendRawFrame(quint32 frameId, const QByteArray &payload)
{
    if (!isConnected())
        return false;
    QCanBusFrame frame(frameId, payload);
    return m_canDevice->writeFrame(frame);
}

void CanManager::processReceivedFrames()
{
    if (!m_canDevice)
        return;

    while (m_canDevice->framesAvailable() > 0) {
        const QCanBusFrame frame = m_canDevice->readFrame();
        if (frame.frameType() != QCanBusFrame::DataFrame)
            continue;

        const quint32 id = frame.frameId();
        const QByteArray payload = frame.payload();

        if (id == CAN_ID_TELEMETRY && payload.size() >= 8) {
            struct CanTelemetry tel = {};
            can_unpack_telemetry(reinterpret_cast<const uint8_t *>(payload.constData()), &tel);
            m_data.setPot32(tel.speed);
            m_data.setPot33(tel.rpm);
            m_data.setPot34(tel.fuel);
            m_data.setTemp(tel.temp);
            emit espDataUpdated();
        } else if (id == CAN_ID_STATUS && payload.size() >= 6) {
            struct CanStatus st = {};
            can_unpack_status(reinterpret_cast<const uint8_t *>(payload.constData()), &st);
            m_data.setHumid(st.humid);

            QVector<int> btns(10, 0);
            for (int i = 0; i < 8; ++i)
                btns[i] = (st.button_mask & (1u << i)) ? 1 : 0;
            btns[8] = st.temp_alarm ? 1 : 0;
            btns[9] = st.fuel_alarm ? 1 : 0;
            m_data.setButtons(btns);
            m_data.setEcuVersion(QStringLiteral("%1.%2").arg(st.fw_major).arg(st.fw_minor));
            emit espDataUpdated();
        } else if (id == CAN_ID_FOTA_RESP && payload.size() >= 4) {
            const auto *d = reinterpret_cast<const uint8_t *>(payload.constData());
            emit fotaResponseReceived(d[0], can_get_u16_le(&d[1]), d[3]);
        }
    }
}

void CanManager::handleError(QCanBusDevice::CanBusError error)
{
    if (error != QCanBusDevice::NoError && m_canDevice) {
        qWarning() << "[CAN] Device error:" << m_canDevice->errorString();
    }
}
