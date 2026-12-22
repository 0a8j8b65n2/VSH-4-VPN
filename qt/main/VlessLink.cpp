#include "VlessLink.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonValue>
#include <QRegularExpression>
#include <QStringList>
#include <QUrl>

namespace {

int hexValue(QChar c)
{
    if (c >= QLatin1Char('0') && c <= QLatin1Char('9'))
        return c.unicode() - '0';
    if (c >= QLatin1Char('a') && c <= QLatin1Char('f'))
        return c.unicode() - 'a' + 10;
    if (c >= QLatin1Char('A') && c <= QLatin1Char('F'))
        return c.unicode() - 'A' + 10;
    return -1;
}

QString decodeComponent(const QString &text)
{
    const QByteArray bytes = text.toUtf8();
    QByteArray out;
    out.reserve(bytes.size());
    for (int i = 0; i < bytes.size(); ++i) {
        if (bytes.at(i) == '%' && i + 2 < bytes.size()) {
            const int hi = hexValue(QChar(bytes.at(i + 1)));
            const int lo = hexValue(QChar(bytes.at(i + 2)));
            if (hi >= 0 && lo >= 0) {
                out.append(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        out.append(bytes.at(i));
    }
    return QString::fromUtf8(out);
}

QJsonArray localBypassRules()
{
    QJsonArray rules;
    QJsonObject direct;
    direct.insert(QStringLiteral("type"), QStringLiteral("field"));
    direct.insert(QStringLiteral("ip"), QJsonArray{
        QStringLiteral("10.0.0.0/8"),
        QStringLiteral("172.16.0.0/12"),
        QStringLiteral("192.168.0.0/16"),
        QStringLiteral("127.0.0.0/8"),
        QStringLiteral("169.254.0.0/16"),
        QStringLiteral("::1/128"),
        QStringLiteral("fc00::/7"),
        QStringLiteral("fe80::/10"),
    });
    direct.insert(QStringLiteral("outboundTag"), QStringLiteral("direct"));
    rules.append(direct);
    QJsonObject proxy;
    proxy.insert(QStringLiteral("type"), QStringLiteral("field"));
    proxy.insert(QStringLiteral("network"), QStringLiteral("tcp,udp"));
    proxy.insert(QStringLiteral("outboundTag"), QStringLiteral("proxy"));
    rules.append(proxy);
    return rules;
}

}

namespace VlessLink {

bool looksLikeLink(const QString &text)
{
    const QString trimmed = text.trimmed();
    return trimmed.startsWith(QStringLiteral("vless://"), Qt::CaseInsensitive);
}

QStringList extractLinks(const QString &text)
{
    QStringList result;
    const QRegularExpression expression(QStringLiteral("vless://[^\\s\"'<>]+"),
                                        QRegularExpression::CaseInsensitiveOption);
    auto matches = expression.globalMatch(text);
    while (matches.hasNext()) {
        const auto match = matches.next();
        QString link = match.captured(0).trimmed();
        while (!link.isEmpty() && (link.endsWith(QLatin1Char(')')) || link.endsWith(QLatin1Char(']'))
                                   || link.endsWith(QLatin1Char('}')) || link.endsWith(QLatin1Char(','))
                                   || link.endsWith(QLatin1Char('.')) || link.endsWith(QLatin1Char(';'))))
            link.chop(1);
        if (!link.isEmpty())
            result.append(link);
    }
    result.removeDuplicates();
    return result;
}

bool parse(const QString &link, QJsonObject *raw, QString *error)
{
    if (raw)
        *raw = QJsonObject();
    const QString input = link.trimmed();
    if (!input.startsWith(QStringLiteral("vless://"), Qt::CaseInsensitive)) {
        if (error)
            *error = QStringLiteral("Ссылка должна начинаться с vless://");
        return false;
    }

    QString body = input.mid(8);
    QString fragment;
    const int hashIndex = body.indexOf(QLatin1Char('#'));
    if (hashIndex >= 0) {
        fragment = body.mid(hashIndex + 1);
        body.truncate(hashIndex);
    }
    QString query;
    const int queryIndex = body.indexOf(QLatin1Char('?'));
    if (queryIndex >= 0) {
        query = body.mid(queryIndex + 1);
        body.truncate(queryIndex);
    }

    const int atIndex = body.lastIndexOf(QLatin1Char('@'));
    if (atIndex <= 0) {
        if (error)
            *error = QStringLiteral("В ссылке не найден UUID");
        return false;
    }
    const QString id = decodeComponent(body.left(atIndex)).trimmed();
    if (id.isEmpty()) {
        if (error)
            *error = QStringLiteral("В ссылке не найден UUID");
        return false;
    }

    QString hostPort = body.mid(atIndex + 1).trimmed();
    while (hostPort.endsWith(QLatin1Char('/')))
        hostPort.chop(1);
    if (hostPort.isEmpty()) {
        if (error)
            *error = QStringLiteral("В ссылке не указан адрес сервера");
        return false;
    }

    QString host;
    QString portText;
    if (hostPort.startsWith(QLatin1Char('['))) {
        const int close = hostPort.indexOf(QLatin1Char(']'));
        if (close < 0) {
            if (error)
                *error = QStringLiteral("Некорректный IPv6-адрес сервера");
            return false;
        }
        host = hostPort.mid(1, close - 1);
        if (close + 1 < hostPort.size() && hostPort.at(close + 1) == QLatin1Char(':'))
            portText = hostPort.mid(close + 2);
        else
            portText = QStringLiteral("443");
    } else {
        const int colon = hostPort.lastIndexOf(QLatin1Char(':'));
        if (colon > 0) {
            host = hostPort.left(colon);
            portText = hostPort.mid(colon + 1);
        } else {
            host = hostPort;
            portText = QStringLiteral("443");
        }
    }
    host = decodeComponent(host).trimmed();
    bool portOk = false;
    const int port = portText.toInt(&portOk);
    if (host.isEmpty() || !portOk || port <= 0 || port > 65535) {
        if (error)
            *error = QStringLiteral("Некорректный адрес или порт сервера");
        return false;
    }

    QHash<QString, QString> params;
    const QStringList pairs = query.split(QLatin1Char('&'), Qt::SkipEmptyParts);
    for (const QString &pair : pairs) {
        const int equal = pair.indexOf(QLatin1Char('='));
        const QString key = equal >= 0 ? pair.left(equal) : pair;
        const QString value = equal >= 0 ? pair.mid(equal + 1) : QString();
        params.insert(decodeComponent(key).toLower(), decodeComponent(value));
    }

    const QString networkRaw = params.value(QStringLiteral("type"), QStringLiteral("tcp")).toLower();
    QString network = networkRaw;
    if (network == QStringLiteral("websocket"))
        network = QStringLiteral("ws");
    else if (network == QStringLiteral("splithttp"))
        network = QStringLiteral("xhttp");
    else if (network.isEmpty())
        network = QStringLiteral("tcp");

    const QString security = params.value(QStringLiteral("security"), QStringLiteral("none")).toLower();
    const QString flow = params.value(QStringLiteral("flow"));
    const QString sni = params.value(QStringLiteral("sni"));
    const QString fp = params.value(QStringLiteral("fp"));
    const QString pbk = params.value(QStringLiteral("pbk"));
    const QString sid = params.value(QStringLiteral("sid"));
    const QString spx = params.value(QStringLiteral("spx"));
    const QString headerType = params.value(QStringLiteral("headerType")).toLower();
    const QString path = params.value(QStringLiteral("path"));
    const QString hostHeader = params.value(QStringLiteral("host"));
    const QString mode = params.value(QStringLiteral("mode"));
    const QString serviceName = params.value(QStringLiteral("serviceName"));
    const QString encryption = params.value(QStringLiteral("encryption"), QStringLiteral("none"));

    if (security == QStringLiteral("reality")) {
        if (pbk.isEmpty()) {
            if (error)
                *error = QStringLiteral("В ссылке REALITY не указан public key (pbk)");
            return false;
        }
        if (sni.isEmpty()) {
            if (error)
                *error = QStringLiteral("В ссылке REALITY не указан SNI (sni)");
            return false;
        }
    }

    QJsonObject user;
    user.insert(QStringLiteral("id"), id);
    user.insert(QStringLiteral("encryption"), encryption.isEmpty() ? QStringLiteral("none") : encryption);
    user.insert(QStringLiteral("flow"), flow);

    QJsonObject vnext;
    vnext.insert(QStringLiteral("address"), host);
    vnext.insert(QStringLiteral("port"), port);
    vnext.insert(QStringLiteral("users"), QJsonArray{user});

    QJsonObject settings;
    settings.insert(QStringLiteral("vnext"), QJsonArray{vnext});

    QJsonObject stream;
    stream.insert(QStringLiteral("network"), network);
    stream.insert(QStringLiteral("security"), security);

    if (security == QStringLiteral("reality")) {
        QJsonObject reality;
        reality.insert(QStringLiteral("serverName"), sni);
        reality.insert(QStringLiteral("fingerprint"), fp.isEmpty() ? QStringLiteral("firefox") : fp);
        reality.insert(QStringLiteral("publicKey"), pbk);
        reality.insert(QStringLiteral("shortId"), sid);
        reality.insert(QStringLiteral("spiderX"), spx.isEmpty() ? QStringLiteral("/") : spx);
        stream.insert(QStringLiteral("realitySettings"), reality);
    } else if (security == QStringLiteral("tls")) {
        QJsonObject tls;
        tls.insert(QStringLiteral("serverName"), sni.isEmpty() ? host : sni);
        if (!fp.isEmpty())
            tls.insert(QStringLiteral("fingerprint"), fp);
        const QString allowInsecure = params.value(QStringLiteral("allowInsecure"),
                                                   params.value(QStringLiteral("insecure")));
        if (allowInsecure == QStringLiteral("1") || allowInsecure.toLower() == QStringLiteral("true"))
            tls.insert(QStringLiteral("allowInsecure"), true);
        const QString alpn = params.value(QStringLiteral("alpn"));
        if (!alpn.isEmpty()) {
            QJsonArray list;
            for (const QString &item : alpn.split(QLatin1Char(','), Qt::SkipEmptyParts))
                list.append(item.trimmed());
            if (!list.isEmpty())
                tls.insert(QStringLiteral("alpn"), list);
        }
        stream.insert(QStringLiteral("tlsSettings"), tls);
    }

    if (network == QStringLiteral("tcp")) {
        if (!headerType.isEmpty() && headerType != QStringLiteral("none")) {
            QJsonObject header;
            header.insert(QStringLiteral("type"), headerType);
            QJsonObject tcp;
            tcp.insert(QStringLiteral("header"), header);
            stream.insert(QStringLiteral("tcpSettings"), tcp);
        }
    } else if (network == QStringLiteral("ws")) {
        QJsonObject ws;
        ws.insert(QStringLiteral("path"), path.isEmpty() ? QStringLiteral("/") : path);
        const QString wsHost = hostHeader.isEmpty() ? sni : hostHeader;
        if (!wsHost.isEmpty()) {
            QJsonObject headers;
            headers.insert(QStringLiteral("Host"), wsHost);
            ws.insert(QStringLiteral("headers"), headers);
        }
        stream.insert(QStringLiteral("wsSettings"), ws);
    } else if (network == QStringLiteral("grpc")) {
        QJsonObject grpc;
        if (!serviceName.isEmpty())
            grpc.insert(QStringLiteral("serviceName"), serviceName);
        if (!mode.isEmpty())
            grpc.insert(QStringLiteral("multiMode"), mode == QStringLiteral("multi"));
        stream.insert(QStringLiteral("grpcSettings"), grpc);
    } else if (network == QStringLiteral("httpupgrade")) {
        QJsonObject upgrade;
        upgrade.insert(QStringLiteral("path"), path.isEmpty() ? QStringLiteral("/") : path);
        const QString upgradeHost = hostHeader.isEmpty() ? sni : hostHeader;
        if (!upgradeHost.isEmpty())
            upgrade.insert(QStringLiteral("host"), upgradeHost);
        stream.insert(QStringLiteral("httpupgradeSettings"), upgrade);
    } else if (network == QStringLiteral("xhttp")) {
        QJsonObject xhttp;
        xhttp.insert(QStringLiteral("path"), path.isEmpty() ? QStringLiteral("/") : path);
        const QString xhttpHost = hostHeader.isEmpty() ? sni : hostHeader;
        if (!xhttpHost.isEmpty())
            xhttp.insert(QStringLiteral("host"), xhttpHost);
        if (!mode.isEmpty())
            xhttp.insert(QStringLiteral("mode"), mode);
        stream.insert(QStringLiteral("xhttpSettings"), xhttp);
    }

    QJsonObject proxy;
    proxy.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
    proxy.insert(QStringLiteral("protocol"), QStringLiteral("vless"));
    proxy.insert(QStringLiteral("settings"), settings);
    proxy.insert(QStringLiteral("streamSettings"), stream);

    QJsonObject direct;
    direct.insert(QStringLiteral("tag"), QStringLiteral("direct"));
    direct.insert(QStringLiteral("protocol"), QStringLiteral("freedom"));
    QJsonObject directSettings;
    directSettings.insert(QStringLiteral("domainStrategy"), QStringLiteral("UseIP"));
    direct.insert(QStringLiteral("settings"), directSettings);

    QJsonObject block;
    block.insert(QStringLiteral("tag"), QStringLiteral("block"));
    block.insert(QStringLiteral("protocol"), QStringLiteral("blackhole"));

    QJsonObject socks;
    socks.insert(QStringLiteral("listen"), QStringLiteral("127.0.0.1"));
    socks.insert(QStringLiteral("port"), 10808);
    socks.insert(QStringLiteral("protocol"), QStringLiteral("socks"));
    socks.insert(QStringLiteral("tag"), QStringLiteral("socks"));
    QJsonObject socksSettings;
    socksSettings.insert(QStringLiteral("auth"), QStringLiteral("noauth"));
    socksSettings.insert(QStringLiteral("udp"), true);
    socks.insert(QStringLiteral("settings"), socksSettings);

    QJsonObject http;
    http.insert(QStringLiteral("listen"), QStringLiteral("127.0.0.1"));
    http.insert(QStringLiteral("port"), 10809);
    http.insert(QStringLiteral("protocol"), QStringLiteral("http"));
    http.insert(QStringLiteral("tag"), QStringLiteral("http"));
    QJsonObject httpSettings;
    httpSettings.insert(QStringLiteral("allowTransparent"), false);
    http.insert(QStringLiteral("settings"), httpSettings);

    QJsonObject routing;
    routing.insert(QStringLiteral("domainStrategy"), QStringLiteral("AsIs"));
    routing.insert(QStringLiteral("rules"), localBypassRules());

    QJsonObject log;
    log.insert(QStringLiteral("loglevel"), QStringLiteral("Warning"));

    QString remarks = decodeComponent(fragment).trimmed();
    if (remarks.isEmpty())
        remarks = sni.isEmpty() ? host : sni;

    QJsonObject config;
    config.insert(QStringLiteral("inbounds"), QJsonArray{socks, http});
    config.insert(QStringLiteral("outbounds"), QJsonArray{proxy, direct, block});
    config.insert(QStringLiteral("routing"), routing);
    config.insert(QStringLiteral("log"), log);
    config.insert(QStringLiteral("remarks"), remarks);
    if (raw)
        *raw = config;
    return true;
}

}
