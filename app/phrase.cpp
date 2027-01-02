// SPDX-License-Identifier: AGPL-3.0-or-later
// La recherche écrite comme on parle : « mes défaites avec les Noirs en 2026 contre Dupont ».
// Chaque mot reconnu devient un filtre ordinaire, montré et modifiable ; le reste cherche une
// ouverture, puis un nom. Rien n'est deviné en silence.
#include "controller.h"
#include <QDate>
#include <QRegularExpression>
#include <algorithm>

namespace {
// Le début des mots, dans les quinze langues, sans accents ni majuscules. Une racine chinoise
// se cherche partout dans le mot, qui n'a pas d'espaces.
struct Concept {
    const char *key;
    const char *stems;
};
constexpr Concept concepts[]{
    {"mine", "mes mon ma my mis mio miei mie mia meine mein meus minhas minha mijn moje moj moi мои мой моя мои мої мій моя benim μου mening 我"},
    {"win", "victoire gagn win won victori ganad ganar sieg gewonn gewinn vint vitto vitor ganh winst wygran zwyci vyhr vitez побед выигр перемог вигра kazan galib νικη νικε κερδ galab yutgan yutuq 胜 赢"},
    {"loss", "defait perdu perte loss lost lose losing derrot perdid perdi niederlag verlor sconfitt pers verlies verliez przegr poraz prohr проигр пораж програ пораз kayb yenil maglub ηττα ηττε χαμεν yutqaz 负 输"},
    {"draw", "nul draw tablas unentschied remis remiz patta patte empat ничь нічи berabere ισοπαλ durang 和"},
    {"white", "blanc white blanco blanca weiss weis bianc branc wit bial bily bile бела белы біли біла біло beyaz λευκ oq oqlar 白"},
    {"black", "noir black negr schwarz nero neri pret zwart czarn cern черн чорн siyah μαυρ qora 黑"},
    {"against", "contre against versus vs contra gegen contro tegen przeciw proti против проти karsi εναντι qarshi 对"},
    {"since", "depuis since desde seit dal dall from sinds od с з від от beri απο dan 自 从 以来"},
    {"before", "avant before antes vor prima voor przed pred до once πριν oldin 之前"},
    {"commented", "comment annot kommentier anota commentat coment koment комм комент yorum σχολι izoh 评"},
    {"favorite", "favor favour preferi lieblings preferit ulubion obliben избран улюблен αγαπημ sevimli 收藏"},
    {"short", "court short corta kurz brev curta kort krotk kratk корот коротк kisa συντομ qisqa 短"},
    {"endgame", "finale endgame ending endspiel finali eindspel koncowk koncovk эндшп ендшп окончан закінчен final oyunsonu φιναλ endshpil 残局"},
    {"rooks", "tour rook torre turm torri toren wiez vezo ладе туро тури kale πυργ rux 车"},
    {"queens", "dame queen dama damsk damov hetman ферз ferz vezir βασιλ farzin 后"},
    {"pawns", "pion pawn peon bauer pedon peao peoes pesc пеш піш piyon πιον piyoda 兵"},
};
// Mots-outils qui ne cherchent rien.
constexpr const char *idle = "les la le des de du un une en avec dans et l d parties partie jouees jouee que j ai ou par pour the with in of and games game i played a an as los las el con partidas partida del y die der das mit und partien im in ein il lo gli con nel partite e o os as com jogos partidas met en het partijen de w z i partie partii s v a partie партии партія партії в с и з і ile ve oyun oyunlar με και τα το οι παρτιδες παρτιδα bilan va partiyalar elo ten tan 执 的 局 年 对局 的局 年的";

QString plain(const QString &word) {
    auto text = word.normalized(QString::NormalizationForm_D).toLower();
    text.removeIf([](QChar c) { return c.category() == QChar::Mark_NonSpacing || c == '\'' || c == u'’' || c == u'ʻ' || c == u'‘'; });
    return text.replace(u'ß', "ss").replace(u'ł', 'l').replace(u'ı', 'i');
}
QString conceptOf(const QString &word) {
    for (const auto &each : concepts)
        for (const auto &stem : QString::fromUtf8(each.stems).split(' ')) {
            const auto root = plain(stem);
            // Une racine courte doit être le mot entier : « ma » n'est pas le début de « Magnus ».
            const bool chinese = root[0].unicode() >= 0x4e00 && root[0].unicode() < 0xa000;
            if (chinese ? word.contains(root) : root.size() <= 3 ? word == root : word.startsWith(root))
                return each.key;
        }
    return {};
}
// Le chinois s'écrit sans espaces : on en met autour des mots que l'on connaît.
QString spaced(QString text) {
    static const QRegularExpression known("(我|胜|赢|负|输|以来|之前|自从|收藏|残局|(?<=执)[黑白]|[0-9]{4}|(?<=[0-9])年)");
    static const QRegularExpression han("\\p{Han}");
    return text.contains(han) ? text.replace(known, " \\1 ") : text;
}
// « 2024'ten beri », « 2024 dan beri » : le mot qui situe l'année vient après elle.
QString placed(const QStringList &words, qsizetype year) {
    for (qsizetype i = year + 1; i < qMin(words.size(), year + 3); ++i)
        if (const auto next = plain(words[i]); QStringList{"beri", "dan", "以来"}.contains(next))
            return "since";
        else if (QStringList{"once", "oncesi", "oldin", "之前"}.contains(next))
            return "before";
    return {};
}
} // namespace

QVariantMap Controller::understandSearch(const QString &text) const {
    static const QRegularExpression separators("[\\s,;:.!?«»\"]+"), eco("^([a-e][0-9]{2})(?:-([a-e][0-9]{2}))?$"), elo("^([0-9]{4})\\+$"), dated("^([0-9]{4})(?:[td][ae]n?)?$");
    static const QStringList ignored = [] {
        QStringList words;
        for (const auto &word : QString::fromUtf8(idle).split(' '))
            words << plain(word);
        return words;
    }();
    QVariantMap filters;
    QString result, side, outcome;
    QStringList rest, name;
    QVariantList understood;
    bool mine = false, favorite = false, naming = false;
    const auto read = [&](const QString &key, const QVariant &value = {}) { understood << QVariantMap{{"key", key}, {"value", value}}; };
    // « l'Italienne » : l'article s'en va avec son apostrophe.
    auto cleaned = text.left(300);
    cleaned.replace(QRegularExpression("(^|\\s)(?:[lLdDjJqQ]|qu|dell|nell)['’]"), "\\1");
    const auto words = spaced(cleaned).split(separators, Qt::SkipEmptyParts);
    // « rook endings », « Turmendspiele » : la pièce peut venir avant la finale, ou y être collée.
    const bool endgame = std::ranges::any_of(words, [](const QString &each) {
        const auto word = plain(each);
        return conceptOf(word) == "endgame" || word.contains("endspiel") || word.contains("eindspel");
    });
    for (qsizetype i = 0; i < words.size(); ++i) {
        const auto word = plain(words[i]);
        if (word.isEmpty())
            continue;
        const auto before = i > 0 ? plain(words[i - 1]) : QString();
        if (const auto m = dated.match(word); m.hasMatch()) {
            const int value = m.captured(1).toInt();
            naming = false;
            if (before == "elo" || value > QDate::currentDate().year() + 1) {
                filters["minElo"] = value;
                read("elo", value);
            } else {
                auto when = conceptOf(before);
                if (when != "since" && when != "before")
                    when = before.size() <= 3 && i > 1 ? conceptOf(plain(words[i - 2])) : QString(); // « από το 2024 »
                if (when != "since" && when != "before")
                    when = placed(words, i);
                if (when != "before") {
                    filters["dateFrom"] = m.captured(1) + ".01.01";
                    read(when == "since" ? "since" : "year", value);
                } else
                    read("before", value);
                if (when != "since")
                    filters["dateTo"] = when == "before" ? QString::number(value - 1) + ".12.31" : m.captured(1) + ".12.31";
            }
            continue;
        }
        if (const auto m = elo.match(word); m.hasMatch()) {
            filters["minElo"] = m.captured(1).toInt();
            read("elo", m.captured(1).toInt());
            continue;
        }
        if (const auto m = eco.match(word); m.hasMatch()) {
            filters["ecoFrom"] = m.captured(1).toUpper();
            filters["ecoTo"] = (m.captured(2).isEmpty() ? m.captured(1) : m.captured(2)).toUpper();
            read("eco", m.captured(2).isEmpty() ? m.captured(1).toUpper() : m.captured(1).toUpper() + "–" + m.captured(2).toUpper());
            continue;
        }
        const auto key = conceptOf(word);
        if (key == "against") {
            naming = true;
            continue;
        }
        if (naming && (key.isEmpty() || words[i][0].isUpper()) && !(key == "since" || key == "before")) {
            if (!name.isEmpty() || !ignored.contains(word))
                name << words[i];
            continue;
        }
        if (!key.isEmpty())
            naming = false;
        if (key == "mine")
            mine = true;
        else if (key == "win" || key == "loss" || key == "draw")
            // « yenilgilerim », « mag‘lubiyatlarim » : le possessif est dans le mot.
            outcome = key, mine |= word.endsWith("lerim") || word.endsWith("larim");
        else if (key == "white" || key == "black")
            side = key;
        else if (key == "commented")
            filters["annotated"] = true, read(key);
        else if (key == "favorite")
            favorite = true, read(key);
        else if (key == "short")
            filters["maxPlies"] = 50, read(key);
        else if (key == "endgame")
            continue;
        else if (endgame && (key == "rooks" || key == "queens" || key == "pawns"))
            filters["endgame"] = key;
        else if (key != "since" && key != "before" && !ignored.contains(word))
            rest << words[i];
    }
    const auto own = ownNames();
    // « Victoires des Blancs » est un résultat ; « mes victoires » dépend de mon camp.
    if (mine && !own.isEmpty()) {
        filters["players"] = own;
        read("mine");
        if (!side.isEmpty())
            filters["side"] = side, read(side);
        if (!outcome.isEmpty())
            filters["outcome"] = outcome, read(outcome);
    } else {
        if (!side.isEmpty())
            read(side);
        if (!outcome.isEmpty())
            read(outcome);
        if (outcome == "draw")
            result = "1/2-1/2";
        else if (!outcome.isEmpty() && !side.isEmpty())
            result = (outcome == "win") == (side == "white") ? "1-0" : "0-1";
    }
    if (!name.isEmpty()) {
        filters["player"] = name.join(' ');
        read("against", name.join(' '));
    }
    if (endgame)
        read("endgame", filters.value("endgame"));
    QString query;
    if (const auto wanted = rest.join(' '); !wanted.isEmpty()) {
        auto tried = filters;
        tried["openingName"] = wanted;
        if (const auto resolved = openingFilters(tried); !resolved.value("openingCodes").toStringList().isEmpty()) {
            filters = resolved;
            read("opening", wanted);
        } else {
            query = wanted;
            read("text", wanted);
        }
    }
    return {{"filters", filters}, {"result", result}, {"query", query}, {"favorite", favorite}, {"parts", understood}, {"noProfile", mine && own.isEmpty()}};
}
