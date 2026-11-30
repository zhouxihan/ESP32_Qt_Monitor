#include "mqttclient.h"
#include <QDebug>

MqttClient::MqttClient(QObject *parent)
    : QObject(parent)
{
    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected,
            this, &MqttClient::onConnected);
    connect(m_socket, &QTcpSocket::disconnected,
            this, &MqttClient::onDisconnected);
    connect(m_socket, &QTcpSocket::readyRead,
            this, &MqttClient::onReadyRead);
    connect(m_socket, &QAbstractSocket::errorOccurred,
            this, &MqttClient::onSocketError);

    m_pingTimer = new QTimer(this);
    m_pingTimer->setInterval(m_keepAlive * 1000);
    connect(m_pingTimer, &QTimer::timeout,
            this, &MqttClient::onPingTimeout);

    // 新增：连接超时定时器（5 秒内没建立 TCP / 没收到 CONNACK 就报错）
    m_connectTimer = new QTimer(this);
    m_connectTimer->setInterval(5000);
    m_connectTimer->setSingleShot(true);
    connect(m_connectTimer, &QTimer::timeout,
            this, &MqttClient::onConnectTimeout);
}

MqttClient::~MqttClient()
{
    if (m_connected)
        disconnectFromBroker();
}

// ==================== 对外接口 ====================

void MqttClient::connectToBroker(const QString &host, quint16 port,
                                 const QString &clientId)
{
    m_clientId = clientId;
    m_socket->abort();
    m_buffer.clear();

    qDebug() << "[MQTT] 发起连接" << host << ":" << port
             << "clientId =" << clientId;
    m_connectTimer->start();
    m_socket->connectToHost(host, port);
}

void MqttClient::disconnectFromBroker()
{
    if (!m_connected) return;

    QByteArray packet;
    packet.append(static_cast<char>(P_DISCONNECT));
    packet.append(static_cast<char>(0x00));
    m_socket->write(packet);
    m_socket->flush();

    m_pingTimer->stop();
    m_connectTimer->stop();
    m_connected = false;
    m_socket->disconnectFromHost();
}

void MqttClient::subscribe(const QString &topic, quint8 qos)
{
    if (!m_connected) {
        qDebug() << "[MQTT] 未连接，订阅被忽略:" << topic;
        return;
    }

    QByteArray body;
    quint16 pid = ++m_packetId;
    body.append(static_cast<char>((pid >> 8) & 0xFF));
    body.append(static_cast<char>(pid & 0xFF));
    body.append(encodeString(topic));
    body.append(static_cast<char>(qos & 0x03));

    qDebug() << "[MQTT] 订阅" << topic << "qos =" << qos;
    sendPacket(P_SUBSCRIBE | 0x02, body);
}

void MqttClient::publish(const QString &topic, const QByteArray &payload,
                         quint8 qos, bool retain)
{
    if (!m_connected) return;

    QByteArray body;
    body.append(encodeString(topic));

    if (qos > 0) {
        quint16 pid = ++m_packetId;
        body.append(static_cast<char>((pid >> 8) & 0xFF));
        body.append(static_cast<char>(pid & 0xFF));
    }
    body.append(payload);

    quint8 header = P_PUBLISH;
    if (retain) header |= 0x01;
    header |= static_cast<quint8>((qos & 0x03) << 1);

    sendPacket(header, body);
}

// ==================== 组包 ====================

QByteArray MqttClient::encodeString(const QString &s)
{
    QByteArray utf8 = s.toUtf8();
    QByteArray out;
    quint16 len = static_cast<quint16>(utf8.size());
    out.append(static_cast<char>((len >> 8) & 0xFF));
    out.append(static_cast<char>(len & 0xFF));
    out.append(utf8);
    return out;
}

void MqttClient::encodeRemainingLength(quint32 len, QByteArray &out)
{
    do {
        quint8 byte = len % 128;
        len /= 128;
        if (len > 0)
            byte |= 0x80;
        out.append(static_cast<char>(byte));
    } while (len > 0);
}

void MqttClient::sendPacket(quint8 header, const QByteArray &body)
{
    QByteArray packet;
    packet.append(static_cast<char>(header));
    encodeRemainingLength(static_cast<quint32>(body.size()), packet);
    packet.append(body);

    m_socket->write(packet);
    m_socket->flush();
}

void MqttClient::sendConnect()
{
    QByteArray body;
    body.append(encodeString("MQTT"));
    body.append(static_cast<char>(0x04));   // 协议级别 4 = MQTT 3.1.1

    quint8 connectFlags = 0x02;            // Clean Session = 1
    body.append(static_cast<char>(connectFlags));

    body.append(static_cast<char>((m_keepAlive >> 8) & 0xFF));
    body.append(static_cast<char>(m_keepAlive & 0xFF));

    body.append(encodeString(m_clientId));

    sendPacket(P_CONNECT, body);
}

void MqttClient::sendPingReq()
{
    QByteArray packet;
    packet.append(static_cast<char>(P_PINGREQ));
    packet.append(static_cast<char>(0x00));
    m_socket->write(packet);
    m_socket->flush();
}

// ==================== Socket 槽 ====================

void MqttClient::onConnected()
{
    m_connectTimer->stop();
    qDebug() << "[MQTT] TCP 已建立，发送 CONNECT";
    sendConnect();
}

void MqttClient::onDisconnected()
{
    m_pingTimer->stop();
    m_connectTimer->stop();
    m_connected = false;
    m_buffer.clear();
    qDebug() << "[MQTT] 连接已断开";
    emit disconnected();
}

void MqttClient::onSocketError(QAbstractSocket::SocketError err)
{
    m_connectTimer->stop();
    qDebug() << "[MQTT] Socket 错误 code =" << static_cast<int>(err)
             << m_socket->errorString();
    emit errorOccurred(QString("Socket错误(%1): %2")
                           .arg(static_cast<int>(err))
                           .arg(m_socket->errorString()));
}

void MqttClient::onPingTimeout()
{
    if (m_connected)
        sendPingReq();
}

// 新增：5 秒内没连上或没收到 CONNACK
void MqttClient::onConnectTimeout()
{
    qDebug() << "[MQTT] 连接超时：5 秒内未建立 TCP 或未收到 CONNACK";
    emit errorOccurred("连接超时：请检查 Broker 地址/端口/防火墙");
    m_socket->abort();
}

void MqttClient::onReadyRead()
{
    m_buffer.append(m_socket->readAll());
    parseBuffer();
}

// ==================== 解包 ====================

void MqttClient::parseBuffer()
{
    while (!m_buffer.isEmpty()) {
        if (m_buffer.size() < 2)
            return;

        quint8 header = static_cast<quint8>(m_buffer.at(0));

        quint32 remaining = 0;
        int multiplier = 1;
        int pos = 1;
        bool lengthComplete = false;

        while (pos < m_buffer.size()) {
            quint8 byte = static_cast<quint8>(m_buffer.at(pos));
            remaining += static_cast<quint32>(byte & 0x7F) * multiplier;
            ++pos;
            if ((byte & 0x80) == 0) {
                lengthComplete = true;
                break;
            }
            multiplier *= 128;
            if (multiplier > 128 * 128 * 128) {
                emit errorOccurred("剩余长度字段非法");
                m_buffer.clear();
                return;
            }
        }

        if (!lengthComplete)
            return;

        int totalLen = pos + static_cast<int>(remaining);
        if (m_buffer.size() < totalLen)
            return;

        QByteArray body = m_buffer.mid(pos, static_cast<int>(remaining));
        m_buffer.remove(0, totalLen);

        quint8 type = header & 0xF0;
        switch (type) {
        case P_CONNACK:
            handleConnack(body);
            break;
        case P_PUBLISH:
            handlePublish(header, body);
            break;
        case P_PUBACK:
        case P_SUBACK:
        case P_PINGRESP:
            break;
        default:
            qDebug() << "未处理报文类型:" << Qt::hex << type;
            break;
        }
    }
}

void MqttClient::handleConnack(const QByteArray &body)
{
    if (body.size() < 2) {
        emit errorOccurred("CONNACK 长度异常");
        return;
    }

    quint8 returnCode = static_cast<quint8>(body.at(1));
    qDebug() << "[MQTT] CONNACK returnCode =" << returnCode;

    if (returnCode != 0x00) {
        QString reason;
        switch (returnCode) {
        case 0x01: reason = "协议版本不支持"; break;
        case 0x02: reason = "Client ID 被拒绝"; break;
        case 0x03: reason = "服务不可用"; break;
        case 0x04: reason = "用户名或密码错误"; break;
        case 0x05: reason = "未授权"; break;
        default:   reason = QString("未知错误 %1").arg(returnCode); break;
        }
        emit errorOccurred("连接被拒绝：" + reason);
        m_socket->abort();
        return;
    }

    m_connected = true;
    m_pingTimer->start();
    emit connected();
}

void MqttClient::handlePublish(quint8 header, const QByteArray &body)
{
    if (body.size() < 2)
        return;

    quint16 topicLen = (static_cast<quint8>(body.at(0)) << 8)

                       |  static_cast<quint8>(body.at(1));

    if (body.size() < 2 + topicLen)
        return;

    QString topic = QString::fromUtf8(body.mid(2, topicLen));

    quint8 qos = (header >> 1) & 0x03;
    int payloadStart = 2 + topicLen;

    quint16 pid = 0;
    if (qos > 0) {
        if (body.size() < payloadStart + 2)
            return;
        pid = (static_cast<quint8>(body.at(payloadStart)) << 8)

              |  static_cast<quint8>(body.at(payloadStart + 1));
        payloadStart += 2;
    }

    QByteArray payload = body.mid(payloadStart);

    if (qos == 1) {
        QByteArray ack;
        ack.append(static_cast<char>((pid >> 8) & 0xFF));
        ack.append(static_cast<char>(pid & 0xFF));
        sendPacket(P_PUBACK, ack);
    }

    emit messageReceived(topic, payload);
}