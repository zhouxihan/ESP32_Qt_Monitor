#ifndef MQTTCLIENT_H
#define MQTTCLIENT_H

#include <QObject>
#include <QTcpSocket>
#include <QTimer>
#include <QByteArray>
#include <QString>

// 手写 MQTT 3.1.1 客户端（支持 QoS 0/1）
class MqttClient : public QObject
{
    Q_OBJECT
public:
    explicit MqttClient(QObject *parent = nullptr);
    ~MqttClient();

    void connectToBroker(const QString &host, quint16 port,
                         const QString &clientId);
    void disconnectFromBroker();
    void subscribe(const QString &topic, quint8 qos = 0);
    void publish(const QString &topic, const QByteArray &payload,
                 quint8 qos = 0, bool retain = false);

    bool isConnected() const { return m_connected; }

signals:
    void connected();
    void disconnected();
    void messageReceived(const QString &topic, const QByteArray &payload);
    void errorOccurred(const QString &msg);

private slots:
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void onSocketError(QAbstractSocket::SocketError err);
    void onPingTimeout();
    void onConnectTimeout();      // 新增：连接超时

private:
    enum PacketType {
        P_CONNECT    = 0x10,
        P_CONNACK    = 0x20,
        P_PUBLISH    = 0x30,
        P_PUBACK     = 0x40,
        P_SUBSCRIBE  = 0x80,
        P_SUBACK     = 0x90,
        P_PINGREQ    = 0xC0,
        P_PINGRESP   = 0xD0,
        P_DISCONNECT = 0xE0
    };

    QByteArray encodeString(const QString &s);
    void encodeRemainingLength(quint32 len, QByteArray &out);
    void sendPacket(quint8 header, const QByteArray &body);
    void sendConnect();
    void sendPingReq();

    void parseBuffer();
    void handleConnack(const QByteArray &body);
    void handlePublish(quint8 header, const QByteArray &body);

    QTcpSocket *m_socket = nullptr;
    QTimer     *m_pingTimer = nullptr;
    QTimer     *m_connectTimer = nullptr;   // 新增
    QByteArray  m_buffer;

    QString m_clientId;
    quint16 m_packetId = 0;
    quint16 m_keepAlive = 60;
    bool    m_connected = false;
};

#endif // MQTTCLIENT_H