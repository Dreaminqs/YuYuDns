#pragma once

#include <QNetworkProxy>
#include <QObject>
#include <QTcpServer>
#include <functional>

class QTcpSocket;

// Local HTTP proxy (CONNECT and plain HTTP) that resolves hosts itself and connects through an upstream proxy.
class HttpProxyBridge : public QObject {
    Q_OBJECT
public:
    using ResolveCallback = std::function<void(const QString &ip)>; // empty ip = could not resolve
    using Resolver = std::function<void(const QString &host, ResolveCallback done)>;

    HttpProxyBridge(Resolver resolver, const QNetworkProxy &upstreamProxy, QObject *parent = nullptr);

    bool listen(quint16 port);
    void close();
    quint16 port() const { return m_server.serverPort(); }

private:
    void handleClient(QTcpSocket *client);

    QTcpServer m_server;
    Resolver m_resolver;
    QNetworkProxy m_upstreamProxy;
};
