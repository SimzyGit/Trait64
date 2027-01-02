// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "counted.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QReadWriteLock>
#include <QTranslator>
namespace t64 {
// Immutable offline catalogue. Only presentation strings are translated. The software is
// written in French; each other language has its catalogue in translations/<code>.json,
// looked up by the French text. A phrase missing from a catalogue falls back to English,
// then to French: never to nothing.
class UiTranslator final : public QTranslator {
public:
    UiTranslator() {
        english_ = load("en");
        QCoreApplication::installTranslator(this);
    }
    ~UiTranslator() override { QCoreApplication::removeTranslator(this); }
    // "fr", "en", "es", "de", "it", "pt", "nl", "ru", "uk", "pl", "cs", "tr", "el", "uz", "zh", or "auto" (the system
    // language when it is one of these, else English).
    static QString resolve(const QString &language) {
        if (language != "auto")
            return language;
        switch (QLocale::system().language()) {
        case QLocale::French: return "fr";
        case QLocale::Spanish: return "es";
        case QLocale::German: return "de";
        case QLocale::Italian: return "it";
        case QLocale::Portuguese: return "pt";
        case QLocale::Dutch: return "nl";
        case QLocale::Russian: return "ru";
        case QLocale::Ukrainian: return "uk";
        case QLocale::Polish: return "pl";
        case QLocale::Czech: return "cs";
        case QLocale::Turkish: return "tr";
        case QLocale::Greek: return "el";
        case QLocale::Uzbek: return "uz";
        case QLocale::Chinese: return "zh";
        default: return "en";
        }
    }
    void setLanguage(const QString &language) {
        const auto code = resolve(language);
        // Les nombres et les dates suivent la langue choisie, avec les usages du pays quand
        // c'est aussi celle du système (« fr_CA », « en_GB »).
        const auto system = QLocale::system();
        QLocale::setDefault(system.name().startsWith(code) ? system : QLocale(code));
        QWriteLocker lock(&lock_);
        language_ = code;
        currentCounting = countingOf(code);
        other_ = code == "en" || code == "fr" ? QJsonObject() : load(code);
    }
    bool isEmpty() const override { return false; }
    // Un même mot français peut se traduire de deux façons : qsTr("Annuler", "coup")
    // se cherche sous la clé « Annuler|coup ».
    QString translate(const char *, const char *source, const char *context = nullptr,
                      int = -1) const override {
        const QString text = context && *context
                                 ? QString::fromUtf8(source) + '|' + QString::fromUtf8(context)
                                 : QString::fromUtf8(source);
        QReadLocker lock(&lock_);
        if (language_ == "en") return english_.value(text).toString();
        if (language_ != "fr") {
            const auto found = other_.value(text).toString();
            if (!found.isEmpty()) return found;
            // Qt's own standard buttons, then English for a phrase not translated yet.
            const auto button = buttons(language_).value(text);
            return button.isEmpty() ? english_.value(text).toString() : button;
        }
        return buttons("fr").value(text);
    }
    bool english() const { QReadLocker lock(&lock_); return language_ == "en"; }
    QString language() const { QReadLocker lock(&lock_); return language_; }
    QString display(const QString &text) const {
        auto translated = translate("Trait64",text.toUtf8().constData());
        if (!translated.isEmpty())
            return translated;
        // Les messages du cœur qui finissent par un détail (« Coup illégal : e2e5 ») :
        // le début se traduit, le détail reste tel quel.
        for (const char *separator : {": ", " : ", "≥ "}) {
            const auto cut = text.indexOf(QString::fromUtf8(separator));
            if (cut <= 0)
                continue;
            const auto head = text.left(cut + QString::fromUtf8(separator).size());
            const auto start = translate("Trait64", head.toUtf8().constData());
            if (!start.isEmpty())
{
                const auto rest = text.mid(head.size());
                const auto end = translate("Trait64", rest.toUtf8().constData());
                return start + (end.isEmpty() ? rest : end);
            }
        }
        // L'état d'un moteur, « Stockfish 16 · analyse locale » : le nom reste, la fin se traduit.
        if (const auto cut = text.lastIndexOf(QString::fromUtf8(" · ")); cut > 0) {
            const auto tail = translate("Trait64", text.mid(cut + 3).toUtf8().constData());
            if (!tail.isEmpty())
                return text.left(cut + 3) + tail;
        }
        return text;
    }
private:
    static QJsonObject load(const QString &code) {
        QFile file(":/translations/" + code + ".json");
        return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
    }
    // Built once: translate() is called for every label on screen.
    static const QHash<QString,QString> &buttons(const QString &code) {
        static const QHash<QString,QHash<QString,QString>> all{
            {"es", {{"Close","Cerrar"},{"Cancel","Cancelar"},{"Save","Guardar"},{"Open","Abrir"},{"Yes","Sí"},{"No","No"},{"Apply","Aplicar"},{"Reset","Restablecer"},{"Discard","Descartar"},{"Restore Defaults","Restaurar valores predeterminados"},{"OK","Aceptar"}}},
            {"de", {{"Close","Schließen"},{"Cancel","Abbrechen"},{"Save","Speichern"},{"Open","Öffnen"},{"Yes","Ja"},{"No","Nein"},{"Apply","Anwenden"},{"Reset","Zurücksetzen"},{"Discard","Verwerfen"},{"Restore Defaults","Standardwerte wiederherstellen"}}},
            {"it", {{"Close","Chiudi"},{"Cancel","Annulla"},{"Save","Salva"},{"Open","Apri"},{"Yes","Sì"},{"No","No"},{"Apply","Applica"},{"Reset","Ripristina"},{"Discard","Scarta"},{"Restore Defaults","Ripristina predefiniti"}}},
            {"pt", {{"Close","Fechar"},{"Cancel","Cancelar"},{"Save","Salvar"},{"Open","Abrir"},{"Yes","Sim"},{"No","Não"},{"Apply","Aplicar"},{"Reset","Redefinir"},{"Discard","Descartar"},{"Restore Defaults","Restaurar padrões"}}},
            {"nl", {{"Close","Sluiten"},{"Cancel","Annuleren"},{"Save","Opslaan"},{"Open","Openen"},{"Yes","Ja"},{"No","Nee"},{"Apply","Toepassen"},{"Reset","Herstellen"},{"Discard","Verwerpen"},{"Restore Defaults","Standaardwaarden herstellen"}}},
            {"ru", {{"Close","Закрыть"},{"Cancel","Отмена"},{"Save","Сохранить"},{"Open","Открыть"},{"Yes","Да"},{"No","Нет"},{"Apply","Применить"},{"Reset","Сбросить"},{"Discard","Не сохранять"},{"Restore Defaults","По умолчанию"}}},
            {"uk", {{"Close","Закрити"},{"Cancel","Скасувати"},{"Save","Зберегти"},{"Open","Відкрити"},{"Yes","Так"},{"No","Ні"},{"Apply","Застосувати"},{"Reset","Скинути"},{"Discard","Не зберігати"},{"Restore Defaults","Типові значення"}}},
            {"pl", {{"Close","Zamknij"},{"Cancel","Anuluj"},{"Save","Zapisz"},{"Open","Otwórz"},{"Yes","Tak"},{"No","Nie"},{"Apply","Zastosuj"},{"Reset","Resetuj"},{"Discard","Odrzuć"},{"Restore Defaults","Przywróć domyślne"}}},
            {"cs", {{"Close","Zavřít"},{"Cancel","Zrušit"},{"Save","Uložit"},{"Open","Otevřít"},{"Yes","Ano"},{"No","Ne"},{"Apply","Použít"},{"Reset","Obnovit"},{"Discard","Zahodit"},{"Restore Defaults","Obnovit výchozí"}}},
            {"tr", {{"Close","Kapat"},{"Cancel","İptal"},{"Save","Kaydet"},{"Open","Aç"},{"Yes","Evet"},{"No","Hayır"},{"Apply","Uygula"},{"Reset","Sıfırla"},{"Discard","Kaydetme"},{"Restore Defaults","Varsayılanlara dön"},{"OK","Tamam"}}},
            {"el", {{"Close","Κλείσιμο"},{"Cancel","Άκυρο"},{"Save","Αποθήκευση"},{"Open","Άνοιγμα"},{"Yes","Ναι"},{"No","Όχι"},{"Apply","Εφαρμογή"},{"Reset","Επαναφορά"},{"Discard","Απόρριψη"},{"Restore Defaults","Προεπιλογές"}}},
            {"uz", {{"Close","Yopish"},{"Cancel","Bekor qilish"},{"Save","Saqlash"},{"Open","Ochish"},{"Yes","Ha"},{"No","Yoʻq"},{"Apply","Qoʻllash"},{"Reset","Tiklash"},{"Discard","Saqlamaslik"},{"Restore Defaults","Standart holat"}}},
            {"zh", {{"Close","关闭"},{"Cancel","取消"},{"Save","保存"},{"Open","打开"},{"Yes","是"},{"No","否"},{"Apply","应用"},{"Reset","重置"},{"Discard","不保存"},{"Restore Defaults","恢复默认"},{"OK","确定"}}},
            {"fr", {{"Close","Fermer"},{"Cancel","Annuler"},{"Save","Enregistrer"},{"Open","Ouvrir"},{"Yes","Oui"},{"No","Non"},{"Apply","Appliquer"},{"Reset","Réinitialiser"},{"Discard","Abandonner"},{"Restore Defaults","Rétablir les valeurs par défaut"}}}};
        static const QHash<QString,QString> none;
        const auto found = all.constFind(code);
        return found == all.cend() ? none : *found;
    }
    QJsonObject english_, other_;
    QString language_ = "fr";
    mutable QReadWriteLock lock_;
};
}
