#include "HttpProxyBridge.h"

#include <QHostAddress>
#include <QPointer>
#include <QTcpSocket>
#include <QUrl>
#include <memory>

namespace {

struct ProxyRequest {
    bool valid = false;
    bool isConnect = false;
    QString host;
    quint16 port = 0;
    QByteArray forward; // what the upstream must receive first
};

ProxyRequest parseRequest(const QByteArray &headerBlock, const QByteArray &trailing) {
    ProxyRequest req;
    const QList<QByteArray> lines = headerBlock.split('\n');
    const QList<QByteArray> parts = lines.first().trimmed().split(' ');
    if (parts.size() < 2) return req;

    const QByteArray method = parts[0].toUpper();
    const QString target = QString::fromLatin1(parts[1]);
    req.isConnect = (method == "CONNECT");

    if (req.isConnect) {
        const int colon = target.lastIndexOf(':');
        req.host = colon > 0 ? target.left(colon) : target;
        req.port = colon > 0 ? target.mid(colon + 1).toUShort() : 0;
        if (req.port == 0) req.port = 443;
        if (req.host.startsWith('[') && req.host.endsWith(']')) req.host = req.host.mid(1, req.host.size() - 2);
        req.forward = trailing;
    } else {
        const QUrl u(target);
        req.host = u.host();
        req.port = static_cast<quint16>(u.port(80));
        QString path = u.path(QUrl::FullyEncoded);
        if (path.isEmpty()) path = "/";
        if (u.hasQuery()) path += "?" + u.query(QUrl::FullyEncoded);

        bool isUpgrade = false;
        for (const QByteArray &l : lines) isUpgrade = isUpgrade || l.toLower().startsWith("upgrade:");

        req.forward = method + " " + path.toLatin1() + " " + (parts.size() >= 3 ? parts[2] : QByteArray("HTTP/1.1")) + "\r\n";
        for (int i = 1; i < lines.size(); ++i) {
            const QByteArray ln = lines[i].trimmed();
            const QByteArray lower = ln.toLower();
            if (lower.startsWith("proxy-connection:")) continue;
            if (!isUpgrade && (lower.startsWith("connection:") || lower.startsWith("keep-alive:"))) continue;
            req.forward += ln + "\r\n";
        }
        // This connection is tied to one site, while a client may reuse its proxy connection for any other site
        if (!isUpgrade) req.forward += "Connection: close\r\n";
        req.forward += "\r\n" + trailing;
    }
    req.valid = !req.host.isEmpty();
    return req;
}

void rejectClient(QTcpSocket *client) {
    client->write("HTTP/1.1 502 Bad Gateway\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    client->disconnectFromHost();
}

} // namespace

HttpProxyBridge::HttpProxyBridge(Resolver resolver, const QNetworkProxy &upstreamProxy, QObject *parent)
    : QObject(parent)
    , m_resolver(std::move(resolver))
    , m_upstreamProxy(upstreamProxy)
{
    connect(&m_server, &QTcpServer::newConnection, this, [this]() {
        while (QTcpSocket *client = m_server.nextPendingConnection()) {
            handleClient(client);
        }
    });
}

bool HttpProxyBridge::listen(quint16 port) {
    return m_server.listen(QHostAddress::LocalHost, port);
}

void HttpProxyBridge::close() {
    m_server.close();
}

void HttpProxyBridge::handleClient(QTcpSocket *client) {
    auto reqBuf = std::make_shared<QByteArray>();
    auto handled = std::make_shared<bool>(false);

    connect(client, &QTcpSocket::disconnected, client, &QObject::deleteLater);

    connect(client, &QTcpSocket::readyRead, this, [this, client, reqBuf, handled]() {
        if (*handled) return; // stays buffered in the socket until the upstream is connected
        reqBuf->append(client->readAll());
        const int headerEnd = reqBuf->indexOf("\r\n\r\n");
        if (headerEnd < 0) {
            if (reqBuf->size() > 16384) client->close();
            return;
        }
        *handled = true;

        const ProxyRequest req = parseRequest(reqBuf->left(headerEnd), reqBuf->mid(headerEnd + 4));
        if (!req.valid) {
            client->close();
            return;
        }

        QPointer<QTcpSocket> clientPtr(client);
        m_resolver(req.host, [this, clientPtr, req](const QString &resolvedIp) {
            // clientPtr is also cleared when the bridge itself is destroyed
            if (!clientPtr || clientPtr->state() != QAbstractSocket::ConnectedState) return;
            if (resolvedIp.isEmpty()) {
                rejectClient(clientPtr);
                return;
            }

            auto *upstream = new QTcpSocket(this);
            upstream->setProxy(m_upstreamProxy);
            QPointer<QTcpSocket> upPtr(upstream);
            auto established = std::make_shared<bool>(false);

            connect(upstream, &QTcpSocket::connected, this, [clientPtr, upPtr, req, established]() {
                if (!clientPtr || !upPtr) return;
                *established = true;
                if (req.isConnect) clientPtr->write("HTTP/1.1 200 Connection Established\r\n\r\n");
                if (!req.forward.isEmpty()) upPtr->write(req.forward);

                QObject::connect(clientPtr, &QTcpSocket::readyRead, upPtr, [clientPtr, upPtr]() {
                    if (clientPtr && upPtr) upPtr->write(clientPtr->readAll());
                });
                QObject::connect(upPtr, &QTcpSocket::readyRead, clientPtr, [clientPtr, upPtr]() {
                    if (clientPtr && upPtr) clientPtr->write(upPtr->readAll());
                });
                // Anything received while resolving/connecting already fired its readyRead
                if (clientPtr->bytesAvailable() > 0) upPtr->write(clientPtr->readAll());
            });

            connect(upstream, &QTcpSocket::disconnected, this, [clientPtr, upPtr]() {
                if (clientPtr) clientPtr->disconnectFromHost();
                if (upPtr) upPtr->deleteLater();
            });
            connect(upstream, &QTcpSocket::errorOccurred, this, [clientPtr, upPtr, established](QAbstractSocket::SocketError) {
                if (clientPtr && !*established) rejectClient(clientPtr);
                else if (clientPtr) clientPtr->disconnectFromHost();
                if (upPtr) upPtr->deleteLater();
            });
            connect(clientPtr, &QTcpSocket::disconnected, this, [upPtr]() {
                if (!upPtr) return;
                upPtr->disconnectFromHost();
                if (upPtr->state() == QAbstractSocket::UnconnectedState) upPtr->deleteLater();
            });

            upstream->connectToHost(resolvedIp, req.port);
        });
    });
}
