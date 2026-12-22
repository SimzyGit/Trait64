// SPDX-License-Identifier: AGPL-3.0-or-later
#include "xfcc.h"
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <functional>

namespace t64::xfcc {
namespace {
const QString space = QStringLiteral("http://www.bennedik.com/webservices/XfccBasic");
const QString soap = QStringLiteral("http://schemas.xmlsoap.org/soap/envelope/");

QByteArray envelope(const QString &method, const std::function<void(QXmlStreamWriter &)> &body) {
    QByteArray out;
    QXmlStreamWriter xml(&out);
    xml.writeStartDocument();
    xml.writeNamespace(soap, "soap");
    xml.writeStartElement(soap, "Envelope");
    xml.writeStartElement(soap, "Body");
    xml.writeStartElement(method);
    xml.writeDefaultNamespace(space);
    body(xml);
    xml.writeEndDocument();
    return out;
}
QString escaped(QString value) { return value.replace('\\', "\\\\").replace('"', "\\\""); }
QString pgnOf(const QMap<QString, QString> &g) {
    const auto state = g["result"];
    const auto result = state.startsWith("White") && state != "WhiteDefaulted"   ? "1-0"
                        : state.startsWith("Black") && state != "BlackDefaulted" ? "0-1"
                        : state == "WhiteDefaulted"                              ? "0-1"
                        : state == "BlackDefaulted"                              ? "1-0"
                        : state.startsWith("Draw")                               ? "1/2-1/2"
                                                                                 : "*";
    QString pgn;
    const auto tag = [&](const char *name, const QString &value) {
        if (!value.isEmpty())
            pgn += QString("[%1 \"%2\"]\n").arg(name, escaped(value));
    };
    tag("Event", g["event"]);
    tag("Site", g["site"]);
    tag("Date", g["eventDate"].isEmpty() ? "????.??.??" : g["eventDate"]);
    tag("White", g["white"]);
    tag("Black", g["black"]);
    tag("Result", result);
    if (g["whiteElo"].toInt() > 0)
        tag("WhiteElo", g["whiteElo"]);
    if (g["blackElo"].toInt() > 0)
        tag("BlackElo", g["blackElo"]);
    tag("TimeControl", g["timeControl"]);
    if (g["setup"] == "true" && !g["fen"].isEmpty()) {
        tag("SetUp", "1");
        tag("FEN", g["fen"]);
    }
    // Certains serveurs finissent déjà leurs coups par le résultat.
    auto moves = g["moves"].simplified();
    for (const char *end : {" 1-0", " 0-1", " 1/2-1/2", " *"})
        if (moves.endsWith(end))
            moves.chop(int(qstrlen(end)));
    return pgn + "\n" + moves + " " + result + "\n";
}
} // namespace

QByteArray action(bool move) { return ("\"" + space + (move ? "/MakeAMove" : "/GetMyGames") + "\"").toLatin1(); }

QByteArray gamesRequest(const QString &user, const QString &password) {
    return envelope("GetMyGames", [&](QXmlStreamWriter &xml) {
        xml.writeTextElement("username", user);
        xml.writeTextElement("password", password);
    });
}

QByteArray moveRequest(const QString &user, const QString &password, const Move &move) {
    return envelope("MakeAMove", [&](QXmlStreamWriter &xml) {
        const auto flag = [&](const char *name, bool value) { xml.writeTextElement(name, value ? "true" : "false"); };
        xml.writeTextElement("username", user);
        xml.writeTextElement("password", password);
        xml.writeTextElement("gameId", QString::number(move.game));
        flag("resign", move.resign);
        flag("acceptDraw", move.acceptDraw);
        xml.writeTextElement("movecount", QString::number(move.number));
        xml.writeTextElement("myMove", move.san);
        flag("offerDraw", move.offerDraw);
        flag("claimDraw", false);
        xml.writeTextElement("myMessage", move.message);
    });
}

std::optional<QVariantList> games(const QByteArray &answer) {
    QXmlStreamReader xml(answer);
    QVariantList rows;
    bool known = false;
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        known |= xml.name() == QLatin1String("GetMyGamesResponse");
        if (xml.name() != QLatin1String("XfccGame"))
            continue;
        QMap<QString, QString> g;
        while (xml.readNextStartElement()) {
            const auto name = xml.name().toString();
            g[name] = xml.readElementText(QXmlStreamReader::SkipChildElements);
        }
        rows << QVariantMap{{"id", g["id"].toInt()},
                            {"white", g["white"]},
                            {"black", g["black"]},
                            {"event", g["event"]},
                            {"myTurn", g["myTurn"] == "true" && g["result"] == "Ongoing"},
                            {"hasWhite", g["hasWhite"] == "true"},
                            {"drawOffered", g["drawOffered"] == "true"},
                            {"message", g["message"]},
                            {"days", g["daysPlayer"].toInt()},
                            {"hours", g["hoursPlayer"].toInt()},
                            {"link", g["gameLink"]},
                            {"variant", g["variant"]},
                            {"ongoing", g["result"] == "Ongoing"},
                            {"pgn", pgnOf(g)}};
    }
    if (xml.hasError() || !known)
        return {};
    return rows;
}

QString outcome(const QByteArray &answer) {
    QXmlStreamReader xml(answer);
    while (!xml.atEnd())
        if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("MakeAMoveResult"))
            return xml.readElementText().trimmed();
    return {};
}
} // namespace t64::xfcc
