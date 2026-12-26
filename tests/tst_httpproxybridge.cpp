#include <QtTest>

#include <QTcpSocket>

#include "HttpProxyBridge.h"

// Records what reaches the "website" and answers on demand.
class Site : public QTcpServer {
public:
    QByteArray received;
    QTcpSocket *peer = nullptr;
    Site() {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this]() {
            peer = nextPendingConnection();
            connect(peer, &QTcpSocket::readyRead, this, [this]() { received += peer->readAll(); });
        });
    }
};

class TestHttpProxyBridge : public QObject {
    Q_OBJECT

    static HttpProxyBridge::Resolver resolveTo(const QString &ip, int delayMs = 0) {
        return [ip, delayMs](const QString &, HttpProxyBridge::ResolveCallback done) {
            QTimer::singleShot(delayMs, [ip, done]() { done(ip); });
        };
    }
    static void open(QTcpSocket &client, const HttpProxyBridge &bridge) {
        client.setProxy(QNetworkProxy::NoProxy);
        client.connectToHost(QHostAddress::LocalHost, bridge.port());
        QVERIFY(client.waitForConnected(2000));
    }

private slots:
    void plainHttpUsesOneConnectionPerRequest() {
        Site site;
        HttpProxyBridge bridge(resolveTo("127.0.0.1"), QNetworkProxy::NoProxy);
        QVERIFY(bridge.listen(0));
        QTcpSocket client;
        open(client, bridge);
        const QByteArray host = "first.test:" + QByteArray::number(site.serverPort());
        client.write("GET http://" + host + "/a?b=1 HTTP/1.1\r\nHost: " + host
                     + "\r\nProxy-Connection: keep-alive\r\nConnection: keep-alive\r\n\r\n");
        QTRY_VERIFY(site.received.endsWith("\r\n\r\n"));
        QVERIFY(site.received.startsWith("GET /a?b=1 HTTP/1.1\r\nHost: " + host + "\r\n"));
        // Otherwise the browser sends its next request, for any other site, down this same connection
        QVERIFY(site.received.contains("\r\nConnection: close\r\n"));
        QVERIFY(!site.received.contains("keep-alive"));
    }

    void forwardsABodyThatArrivesWhileResolving() {
        Site site;
        HttpProxyBridge bridge(resolveTo("127.0.0.1", 300), QNetworkProxy::NoProxy);
        QVERIFY(bridge.listen(0));
        QTcpSocket client;
        open(client, bridge);
        client.write("POST http://a.test:" + QByteArray::number(site.serverPort()) + "/ HTTP/1.1\r\nContent-Length: 4\r\n\r\n");
        client.flush();
        QTest::qWait(100);
        client.write("body");
        QTRY_VERIFY_WITH_TIMEOUT(site.received.endsWith("\r\n\r\nbody"), 2000);
    }

    void tunnelsConnectInBothDirections() {
        Site site;
        HttpProxyBridge bridge(resolveTo("127.0.0.1"), QNetworkProxy::NoProxy);
        QVERIFY(bridge.listen(0));
        QTcpSocket client;
        open(client, bridge);
        client.write("CONNECT a.test:" + QByteArray::number(site.serverPort()) + " HTTP/1.1\r\n\r\n");
        QTRY_COMPARE(client.bytesAvailable(), qint64(strlen("HTTP/1.1 200 Connection Established\r\n\r\n")));
        client.readAll();
        client.write("ping");
        QTRY_COMPARE(site.received, QByteArray("ping"));
        site.peer->write("pong");
        QTRY_COMPARE(client.bytesAvailable(), 4);
    }

    void answers502WhenTheHostCannotBeResolved() {
        HttpProxyBridge bridge(resolveTo(QString()), QNetworkProxy::NoProxy);
        QVERIFY(bridge.listen(0));
        QTcpSocket client;
        open(client, bridge);
        client.write("CONNECT blocked.test:443 HTTP/1.1\r\n\r\n");
        QTRY_COMPARE_WITH_TIMEOUT(client.state(), QAbstractSocket::UnconnectedState, 2000);
        QVERIFY(client.readAll().startsWith("HTTP/1.1 502 "));
    }
};

QTEST_GUILESS_MAIN(TestHttpProxyBridge)
#include "tst_httpproxybridge.moc"
