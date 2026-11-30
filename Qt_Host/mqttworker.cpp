#include "mqttworker.h"
#include <QTcpSocket>
#include <QTimer>
#include <QRandomGenerator>
#include<QDatetime>
// ---------- MQTT 报文编码小工具 ----------

// 剩余长度：变长整数（Varint）
static QByteArray encodeRemainingLength(int n) {
    QByteArray out;
    do {
        quint8 b = n % 128;
        n /= 128;
        if (n > 0) b |= 0x80;
        out.append(char(b));
    } while (n > 0);
    return out;
}

// UTF-8 字符串字段：2 字节长度 + 内容
static QByteArray encodeString(const QString &s) {
    QByteArray utf8 = s.toUtf8();
    QByteArray out;
    out.append(char((utf8.size() >> 8) & 0xff));
    out.append(char(utf8.size() & 0xff));
    out.append(utf8);
    return out;
}

MqttWorker::MqttWorker(QObject *parent) : QObject(parent) {}

MqttWorker::~MqttWorker() {
    if (m_socket) {
        m_socket->abort();
        m_socket->deleteLater();
    }
}

// ---------- 对外槽 ----------

void MqttWorker::connectToBroker(const QString &host, quint16 port) {
    m_host = host;
    m_port = port;
    m_clientId = QString("qt_%1_%2")
                     .arg(QRandomGenerator::global()->bounded(100000))
                     .arg(QDateTime::currentMSecsSinceEpoch() % 100000);

    if (!m_socket) {
        m_socket = new QTcpSocket(this);
        connect(m_socket, &QTcpSocket::connected,   this, &MqttWorker::onSocketConnected);
        connect(m_socket, &QTcpSocket::disconnected,this, &MqttWorker::onSocketDisconnected);
        connect(m_socket, &QTcpSocket::errorOccurred, this, &MqttWorker::onSocketError);
        connect(m_socket, &QTcpSocket::readyRead,   this, &MqttWorker::onReadyRead);
    }

    log(QString("正在连接 %1:%2 ...").arg(host).arg(port));
    m_buf.clear();
    m_socket->connectToHost(host, port);
}

void MqttWorker::subscribe(const QString &topic, quint8 qos) {
    Q_UNUSED(qos);
    if (!m_connected) {
        log("尚未连接，订阅暂存（连接成功后自动订阅 esp32s3/data）");
        return;
    }
    sendSubscribe();
}

void MqttWorker::publish(const QString &topic, const QByteArray &payload) {
    if (!m_connected || !m_socket) {
        log("未连接，发布失败");
        return;
    }
    QByteArray body;
    body += encodeString(topic);
    body += payload;

    QByteArray packet;
    packet.append(char(0x30));                 // PUBLISH, QoS0, 无保留
    packet += encodeRemainingLength(body.size());
    packet += body;

    m_socket->write(packet);
    log(QString("PUBLISH %1 -> %2").arg(topic, QString::fromUtf8(payload)));
}

void MqttWorker::disconnectFromBroker() {
    if (m_socket && m_connected) {
        m_socket->write(QByteArray::fromHex("e000"));   // DISCONNECT
        m_socket->flush();
    }
    if (m_pingTimer) m_pingTimer->stop();
    if (m_socket) m_socket->close();
    m_connected = false;
}

// ---------- 网络事件 ----------

void MqttWorker::onSocketConnected() {
    log("TCP 已建立，发送 CONNECT");
    sendConnect();
}

void MqttWorker::onSocketDisconnected() {
    m_connected = false;
    if (m_pingTimer) m_pingTimer->stop();
    log("TCP 已断开");
    emit disconnected();
}

void MqttWorker::onSocketError() {
    log(QString("Socket 错误: %1").arg(m_socket ? m_socket->errorString() : "unknown"));
}

void MqttWorker::onReadyRead() {
    m_buf.append(m_socket->readAll());
    parseBuffer();
}

void MqttWorker::onPingTimeout() {
    sendPing();
}

// ---------- 发送 ----------

void MqttWorker::sendConnect() {
    QByteArray body;
    body += encodeString("MQTT");   // 协议名
    body.append(char(0x04));        // 协议级别 3.1.1
    body.append(char(0x02));        // flags: clean session
    body.append(char(0x00));        // keepalive 高字节
    body.append(char(0x3C));        // keepalive 60s
    body += encodeString(m_clientId);

    QByteArray packet;
    packet.append(char(0x10));      // CONNECT
    packet += encodeRemainingLength(body.size());
    packet += body;

    m_socket->write(packet);
}

void MqttWorker::sendSubscribe() {
    QByteArray body;
    body.append(char((m_subPacketId >> 8) & 0xff));
    body.append(char(m_subPacketId & 0xff));
    body += encodeString("esp32s3/data");
    body.append(char(0x00));        // QoS0

    QByteArray packet;
    packet.append(char(0x82));      // SUBSCRIBE
    packet += encodeRemainingLength(body.size());
    packet += body;

    m_socket->write(packet);
    log("已发送 SUBSCRIBE esp32s3/data");
    ++m_subPacketId;
}

void MqttWorker::sendPing() {
    if (m_socket && m_connected) m_socket->write(QByteArray::fromHex("c000"));
}

void MqttWorker::sendPubAck(quint16 packetId) {
    QByteArray packet;
    packet.append(char(0x40));
    packet.append(char(0x02));
    packet.append(char((packetId >> 8) & 0xff));
    packet.append(char(packetId & 0xff));
    m_socket->write(packet);
}

// ---------- 接收解析 ----------

void MqttWorker::parseBuffer() {
    while (m_buf.size() >= 2) {
        quint8 type = quint8(m_buf[0]);

        // 解析变长剩余长度
        int remaining = 0, shift = 0, idx = 1;
        bool complete = false;
        while (idx < m_buf.size()) {
            quint8 b = quint8(m_buf[idx++]);
            remaining |= (b & 0x7f) << shift;
            shift += 7;
            if (!(b & 0x80)) { complete = true; break; }
        }
        if (!complete) break;                 // 固定头还没收全
        if (idx + remaining > m_buf.size()) break;  // 正文还没收全

        QByteArray body = m_buf.mid(idx, remaining);
        m_buf.remove(0, idx + remaining);

        handlePacket(type, body);
    }
}

void MqttWorker::handlePacket(quint8 type, const QByteArray &body) {
    quint8 cmd = type & 0xf0;

    if (cmd == 0x20) {                        // CONNACK
        if (body.size() >= 2 && quint8(body[1]) == 0x00) {
            m_connected = true;
            log("MQTT 连接成功（CONNACK 0）");
            emit connected();
            sendSubscribe();                  // 连上就订阅数据主题

            if (!m_pingTimer) {
                m_pingTimer = new QTimer(this);
                connect(m_pingTimer, &QTimer::timeout, this, &MqttWorker::onPingTimeout);
            }
            m_pingTimer->start(30000);        // 心跳 30s（keepalive 60s 的一半）
        } else {
            log(QString("CONNACK 失败，返回码=%1")
                    .arg(body.size() >= 2 ? quint8(body[1]) : -1));
        }
    } else if (cmd == 0x90) {                 // SUBACK
        log("SUBACK 收到，订阅生效");
    } else if (cmd == 0x30) {                 // PUBLISH
        quint8 flags = type & 0x0f;
        quint8 qos = (flags >> 1) & 0x03;

        if (body.size() < 2) return;
        int tl = (quint8(body[0]) << 8) | quint8(body[1]);
        if (body.size() < 2 + tl) return;

        QString topic = QString::fromUtf8(body.mid(2, tl));
        QByteArray payload = body.mid(2 + tl);

        if (qos == 1 && body.size() >= 4) {
            quint16 pid = (quint8(body[2 + tl]) << 8) | quint8(body[3 + tl]);
            sendPubAck(pid);
        }

        emit messageReceived(payload, topic);
    } else if (cmd == 0xD0) {                 // PINGRESP
        log("PINGRESP 心跳正常");
    }
}

void MqttWorker::log(const QString &s) {
    emit logMessage(s);
}