#pragma once

#include <QObject>
#include <QByteArray>
#include <QString>

class QTcpSocket;
class QTimer;

// 手写 MQTT 3.1.1 客户端（跑在子线程里，通过信号槽与 UI 通信）
class MqttWorker : public QObject {
    Q_OBJECT
public:
    explicit MqttWorker(QObject *parent = nullptr);
    ~MqttWorker() override;

public slots:
    void connectToBroker(const QString &host, quint16 port);
    void subscribe(const QString &topic, quint8 qos);
    void publish(const QString &topic, const QByteArray &payload);
    void disconnectFromBroker();

signals:
    void connected();
    void disconnected();
    void messageReceived(const QByteArray &payload, const QString &topic);
    void logMessage(const QString &text);

private slots:
    void onSocketConnected();
    void onSocketDisconnected();
    void onSocketError();
    void onReadyRead();
    void onPingTimeout();

private:
    void sendConnect();
    void sendSubscribe();
    void sendPing();
    void sendPubAck(quint16 packetId);
    void parseBuffer();
    void handlePacket(quint8 type, const QByteArray &body);
    void log(const QString &s);

    QTcpSocket *m_socket = nullptr;
    QTimer     *m_pingTimer = nullptr;
    QByteArray  m_buf;
    QString     m_host;
    quint16     m_port = 1883;
    QString     m_clientId;
    bool        m_connected = false;
    quint16     m_subPacketId = 1;
};