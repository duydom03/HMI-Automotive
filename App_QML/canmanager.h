#ifndef CANMANAGER_H
#define CANMANAGER_H

#include <QObject>
#include <QCanBusDevice>
#include <QByteArray>
#include "espdata.h"

class CanManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool connected READ isConnected NOTIFY connectedChanged)

public:
    explicit CanManager(QObject *parent = nullptr);
    ~CanManager() override;

    ESPData *espData() { return &m_data; }
    bool isConnected() const;
    bool sendRawFrame(quint32 frameId, const QByteArray &payload);

signals:
    void espDataUpdated();
    void connectedChanged();
    void fotaResponseReceived(quint8 status, quint16 seq, quint8 errCode);

private slots:
    void processReceivedFrames();
    void handleError(QCanBusDevice::CanBusError error);

private:
    void connectCan(const QString &interfaceName);

    ESPData m_data;
    QCanBusDevice *m_canDevice = nullptr;
};

#endif // CANMANAGER_H
