#pragma once

#include <QByteArray>
#include <QNetworkRequest>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace trace {

enum class BodyKind { None, Json, Xml, Text, Multipart, Form, Binary };
enum class AuthKind { None, Basic, Bearer, ApiKey };

struct Field {
    QString name;
    QString value;
    bool secret = false;
};

struct Part {
    QString name;
    QString value;
    QString file;
};

struct PreparedRequest {
    QNetworkRequest request;
    QByteArray method;
    QByteArray body;
    QList<Part> parts;
    QString file;
    QString checks;
    int timeoutMs = 30000;
    bool multipart = false;
};

struct CurlImport {
    QVariantMap draft;
    QString error;
};

QVariantMap newDraft();
QVariantMap normalizeDraft(const QVariantMap &draft);
QList<Field> parseFields(const QString &text, QChar delimiter, QString &error);
QString writeFields(const QList<Field> &fields, QChar delimiter);
QString publicFields(const QString &text, QChar delimiter, bool allSecret = false);
QVariantMap publicDraft(const QVariantMap &draft);
QString originLabel(const QUrl &url);
PreparedRequest prepareRequest(const QVariantMap &draft, const QString &environment, QString &error);
QVariantList checkResponse(const QString &rules, int status, qint64 elapsed, const QByteArray &body);
CurlImport importCurl(const QString &command);

} // namespace trace
