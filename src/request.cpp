#include "request.h"

#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrlQuery>

namespace trace {
namespace {

const QRegularExpression variable(QStringLiteral(R"(\{\{([A-Za-z_][A-Za-z0-9_.-]*)\}\})"));
const QRegularExpression headerName(QStringLiteral(R"(^[!#$%&'*+.^_`|~0-9A-Za-z-]+$)"));
const QRegularExpression secretKey(QStringLiteral(
    R"((?:^|[_.-])(token|secret|password|passwd|signature|credential|session)(?:$|[_.-])|apikey|accesskey|accesstoken|authtoken|refreshtoken|idtoken|clientsecret|authorization|(^|[-_])cookie$|^x-amz-)"),
    QRegularExpression::CaseInsensitiveOption);

bool isSecretName(QString name)
{
    if (secretKey.match(name).hasMatch())
        return true;
    name.remove(QLatin1Char('-')).remove(QLatin1Char('_'));
    return secretKey.match(name).hasMatch();
}

bool isReference(const QString &value)
{
    const auto match = variable.match(value);
    return match.hasMatch() && match.capturedLength() == value.size();
}

QString publicUrl(QString value)
{
    static const QRegularExpression userInfo(QStringLiteral(R"(^([a-zA-Z][a-zA-Z0-9+.-]*://)[^/@?#]*@)"));
    value.replace(userInfo, QStringLiteral("\\1"));
    const auto queryStart = value.indexOf('?');
    if (queryStart < 0)
        return value;
    const auto fragmentStart = value.indexOf('#', queryStart);
    const auto query = value.mid(queryStart + 1, fragmentStart < 0 ? -1 : fragmentStart - queryStart - 1);
    QStringList kept;
    for (const auto &item : query.split('&', Qt::SkipEmptyParts)) {
        const auto equal = item.indexOf('=');
        const auto key = QUrl::fromPercentEncoding(item.left(equal).toUtf8());
        const auto text = equal < 0 ? QString{} : QUrl::fromPercentEncoding(item.mid(equal + 1).toUtf8());
        if (!isSecretName(key) || isReference(text))
            kept.append(item);
    }
    return value.left(queryStart) + (kept.isEmpty() ? QString() : QStringLiteral("?") + kept.join('&'));
}

QString resolve(const QString &value, const QHash<QString, QString> &variables, QString &error)
{
    QString result;
    qsizetype cursor = 0;
    auto matches = variable.globalMatch(value);
    while (matches.hasNext()) {
        const auto match = matches.next();
        const auto name = match.captured(1);
        const auto found = variables.constFind(name);
        if (found == variables.cend()) {
            error = QStringLiteral("Переменная окружения «%1» не задана.").arg(name);
            return {};
        }
        result += QStringView(value).mid(cursor, match.capturedStart() - cursor);
        result += found.value();
        cursor = match.capturedEnd();
    }
    result += QStringView(value).mid(cursor);
    return result;
}

QByteArray encodedFields(const QList<Field> &fields, bool form = false)
{
    QByteArray result;
    for (const auto &field : fields) {
        if (!result.isEmpty())
            result += '&';
        result += QUrl::toPercentEncoding(field.name) + '=' + QUrl::toPercentEncoding(field.value);
    }
    if (form)
        result.replace("%20", "+");
    return result;
}

QJsonValue jsonField(QJsonValue value, QString path)
{
    if (path == QStringLiteral("$"))
        return value;
    if (path.startsWith(QStringLiteral("$.")))
        path.remove(0, 2);
    else if (path.startsWith('$'))
        path.remove(0, 1);
    static const QRegularExpression arrayIndex(QStringLiteral(R"(\[(\d+)\])"));
    path.replace(arrayIndex, QStringLiteral(".\\1"));
    for (const auto &key : path.split('.', Qt::SkipEmptyParts)) {
        if (value.isObject()) {
            value = value.toObject().value(key);
        } else if (value.isArray()) {
            bool number = false;
            const int index = key.toInt(&number);
            const auto array = value.toArray();
            if (!number || index < 0 || index >= array.size())
                return QJsonValue(QJsonValue::Undefined);
            value = array.at(index);
        } else {
            return QJsonValue(QJsonValue::Undefined);
        }
    }
    return value;
}

} // namespace

QVariantMap newDraft()
{
    return {
        {"name", QString{}}, {"method", QStringLiteral("GET")}, {"url", QString{}},
        {"query", QString{}}, {"headers", QString{}}, {"cookies", QString{}}, {"body", QString{}},
        {"bodyFile", QString{}}, {"bodyKind", int(BodyKind::None)}, {"authKind", int(AuthKind::None)},
        {"authUser", QString{}}, {"authSecret", QString{}}, {"keyName", QStringLiteral("X-API-Key")},
        {"keyInQuery", false}, {"timeout", 30000}, {"redirects", true}, {"maxRedirects", 10},
        {"checks", QString{}}, {"keepBody", false}, {"privateUrl", false}
    };
}

QVariantMap normalizeDraft(const QVariantMap &draft)
{
    auto result = newDraft();
    for (auto it = result.begin(); it != result.end(); ++it) {
        const auto input = draft.constFind(it.key());
        if (input == draft.cend())
            continue;
        switch (it->typeId()) {
        case QMetaType::Bool: *it = input->toBool(); break;
        case QMetaType::Int: *it = input->toInt(); break;
        default: *it = input->toString(); break;
        }
    }
    result["bodyKind"] = qBound(0, result.value("bodyKind").toInt(), int(BodyKind::Binary));
    result["authKind"] = qBound(0, result.value("authKind").toInt(), int(AuthKind::ApiKey));
    result["timeout"] = qBound(1, result.value("timeout").toInt(), 600000);
    result["maxRedirects"] = qBound(1, result.value("maxRedirects").toInt(), 30);
    return result;
}

QList<Field> parseFields(const QString &text, QChar delimiter, QString &error)
{
    QList<Field> fields;
    const auto lines = text.split('\n');
    for (qsizetype row = 0; row < lines.size(); ++row) {
        auto line = lines.at(row).trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        const bool secret = line.startsWith('!');
        if (secret)
            line.remove(0, 1);
        const auto separator = line.indexOf(delimiter);
        const auto name = line.left(separator).trimmed();
        if (separator <= 0 || name.isEmpty()) {
            error = QStringLiteral("Строка %1 должна содержать имя и разделитель «%2».").arg(row + 1).arg(delimiter);
            return {};
        }
        fields.append({name, line.mid(separator + 1).trimmed(), secret});
    }
    return fields;
}

QString writeFields(const QList<Field> &fields, QChar delimiter)
{
    QStringList lines;
    for (const auto &field : fields)
        lines.append((field.secret ? QStringLiteral("!") : QString()) + field.name + delimiter +
                     (delimiter == ':' ? QStringLiteral(" ") : QString()) + field.value);
    return lines.join('\n');
}

QString publicFields(const QString &text, QChar delimiter, bool allSecret)
{
    QString error;
    auto fields = parseFields(text, delimiter, error);
    if (!error.isEmpty())
        return {};
    fields.removeIf([allSecret](const Field &field) {
        auto value = field.value;
        if (field.name.compare("Authorization", Qt::CaseInsensitive) == 0 &&
            (value.startsWith("Bearer ", Qt::CaseInsensitive) || value.startsWith("Basic ", Qt::CaseInsensitive)))
            value = value.mid(value.indexOf(' ') + 1);
        return (allSecret || field.secret || isSecretName(field.name)) && !isReference(value);
    });
    return writeFields(fields, delimiter);
}

QVariantMap publicDraft(const QVariantMap &draft)
{
    auto result = normalizeDraft(draft);
    const auto value = [&](const char *key) { return result.value(QLatin1StringView(key)).toString(); };
    result["url"] = result.value("privateUrl").toBool() ? QString{} : publicUrl(value("url"));
    result["headers"] = publicFields(value("headers"), ':');
    result["query"] = publicFields(value("query"), '=');
    result["cookies"] = publicFields(value("cookies"), '=', true);
    for (const auto *key : {"authUser", "authSecret"})
        if (!isReference(value(key)))
            result[QLatin1StringView(key)] = QString{};

    const auto bodyKind = BodyKind(result.value("bodyKind").toInt());
    if (!result.value("keepBody").toBool() && !isReference(value("body")))
        result["body"] = QString{};
    else if (bodyKind == BodyKind::Multipart) {
        QString error;
        auto fields = parseFields(publicFields(value("body"), '='), '=', error);
        fields.removeIf([](const Field &field) {
            return field.value.startsWith('@') && !isReference(field.value.mid(1));
        });
        result["body"] = writeFields(fields, '=');
    } else if (bodyKind == BodyKind::Form) {
        result["body"] = publicFields(value("body"), '=');
    }
    if (!isReference(value("bodyFile")))
        result["bodyFile"] = QString{};
    QStringList checks;
    for (const auto &line : value("checks").split('\n'))
        if (!line.trimmed().startsWith('!'))
            checks.append(line);
    result["checks"] = checks.join('\n');
    return result;
}

QString originLabel(const QUrl &url)
{
    if (!url.isValid() || url.host().isEmpty())
        return {};
    return url.toString(QUrl::RemoveUserInfo | QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment);
}

PreparedRequest prepareRequest(const QVariantMap &draft, const QString &environment, QString &error)
{
    error.clear();
    constexpr auto http = "http";
    constexpr auto https = "https";
    const auto fields = parseFields(environment, '=', error);
    if (!error.isEmpty())
        return {};
    QHash<QString, QString> variables;
    for (const auto &field : fields)
        variables.insert(field.name, field.value);

    const auto values = normalizeDraft(draft);
    const auto expanded = [&](const char *key) {
        return error.isEmpty() ? resolve(values.value(QLatin1StringView(key)).toString(), variables, error) : QString{};
    };
    const auto expandedFields = [&](const char *key, QChar delimiter) {
        auto items = parseFields(values.value(QLatin1StringView(key)).toString(), delimiter, error);
        for (auto &field : items) {
            if (!error.isEmpty())
                break;
            field.name = resolve(field.name, variables, error);
            if (error.isEmpty())
                field.value = resolve(field.value, variables, error);
        }
        return items;
    };

    PreparedRequest result;
    static const QStringList methods = {"GET", "POST", "PUT", "PATCH", "DELETE", "HEAD", "OPTIONS"};
    const auto method = values.value("method").toString().toUpper();
    if (!methods.contains(method)) {
        error = QStringLiteral("Метод HTTP не поддерживается.");
        return {};
    }
    result.method = method.toLatin1();
    auto url = QUrl(expanded("url").trimmed());
    if (!error.isEmpty())
        return {};
    if (!url.isValid() || url.host().isEmpty() || (url.scheme() != http && url.scheme() != https) || !url.userInfo().isEmpty()) {
        error = QStringLiteral("Укажите URL HTTP или HTTPS без учётных данных.");
        return {};
    }
    url.setFragment({});
    auto query = expandedFields("query", '=');
    auto headers = error.isEmpty() ? expandedFields("headers", ':') : QList<Field>{};
    const auto cookies = error.isEmpty() ? expandedFields("cookies", '=') : QList<Field>{};
    if (!error.isEmpty())
        return {};

    const auto auth = AuthKind(values.value("authKind").toInt());
    if (auth != AuthKind::None) {
        const auto secret = expanded("authSecret");
        if (auth == AuthKind::Basic) {
            const auto user = expanded("authUser");
            headers.append({"Authorization", "Basic " + QString::fromLatin1((user + ':' + secret).toUtf8().toBase64()), true});
        } else if (auth == AuthKind::Bearer) {
            headers.append({"Authorization", "Bearer " + secret, true});
        } else {
            const auto name = expanded("keyName").trimmed();
            if (name.isEmpty() && error.isEmpty())
                error = QStringLiteral("Укажите имя API Key.");
            if (values.value("keyInQuery").toBool())
                query.append({name, secret, true});
            else
                headers.append({name, secret, true});
        }
    }
    if (!error.isEmpty())
        return {};
    if (!query.isEmpty()) {
        auto current = url.query(QUrl::FullyEncoded).toLatin1();
        if (!current.isEmpty())
            current += '&';
        current += encodedFields(query);
        url.setQuery(QString::fromLatin1(current), QUrl::StrictMode);
    }

    if (!cookies.isEmpty()) {
        QStringList values;
        for (const auto &field : cookies) {
            if (!headerName.match(field.name).hasMatch() || field.value.contains(';')) {
                error = QStringLiteral("Некорректное имя или значение cookie.");
                return {};
            }
            values.append(field.name + '=' + field.value);
        }
        headers.append({"Cookie", values.join(QStringLiteral("; ")), true});
    }

    result.request = QNetworkRequest(url);
    result.timeoutMs = values.value("timeout").toInt();
    result.request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
        values.value("redirects").toBool() ? QNetworkRequest::SameOriginRedirectPolicy : QNetworkRequest::ManualRedirectPolicy);
    result.request.setMaximumRedirectsAllowed(values.value("maxRedirects").toInt());

    for (const auto &field : headers) {
        const auto name = field.name.toLatin1();
        if (!headerName.match(field.name).hasMatch() || field.value.contains('\r') || field.value.contains('\n')
            || field.value.contains(QChar::Null) || name.compare("Host", Qt::CaseInsensitive) == 0
            || name.compare("Content-Length", Qt::CaseInsensitive) == 0
            || name.compare("Transfer-Encoding", Qt::CaseInsensitive) == 0) {
            error = QStringLiteral("Некорректный или служебный заголовок запроса.");
            return {};
        }
        result.request.setRawHeader(name, field.value.toUtf8());
    }

    QByteArray contentType;
    switch (BodyKind(values.value("bodyKind").toInt())) {
    case BodyKind::None: break;
    case BodyKind::Json:
        result.body = expanded("body").toUtf8();
        contentType = "application/json; charset=utf-8";
        break;
    case BodyKind::Xml:
        result.body = expanded("body").toUtf8();
        contentType = "application/xml; charset=utf-8";
        break;
    case BodyKind::Text:
        result.body = expanded("body").toUtf8();
        contentType = "text/plain; charset=utf-8";
        break;
    case BodyKind::Form:
        result.body = encodedFields(expandedFields("body", '='), true);
        contentType = "application/x-www-form-urlencoded";
        break;
    case BodyKind::Multipart:
        result.multipart = true;
        for (const auto &field : expandedFields("body", '=')) {
            if (field.name.contains('\r') || field.name.contains('\n') || field.name.contains(QChar::Null)) {
                error = QStringLiteral("Некорректное имя поля form-data.");
                return {};
            }
            result.parts.append(field.value.startsWith('@')
                ? Part{field.name, {}, field.value.mid(1)}
                : Part{field.name, field.value, {}});
        }
        break;
    case BodyKind::Binary:
        result.file = expanded("bodyFile").trimmed();
        if (result.file.isEmpty() && error.isEmpty())
            error = QStringLiteral("Выберите файл для бинарного тела.");
        contentType = "application/octet-stream";
        break;
    }
    if (!contentType.isEmpty() && !result.request.hasRawHeader("Content-Type"))
        result.request.setRawHeader("Content-Type", contentType);
    result.checks = expanded("checks");
    return result;
}

QVariantList checkResponse(const QString &rules, int status, qint64 elapsed, const QByteArray &body)
{
    const auto lines = rules.split('\n');
    QVariantList results;
    QJsonValue root(QJsonValue::Undefined);
    bool parsed = false;
    static const QRegularExpression statusRule(QStringLiteral(R"(^status\s*=\s*(\d+)$)"));
    static const QRegularExpression timeRule(QStringLiteral(R"(^time\s*<=\s*(\d+)$)"));
    static const QRegularExpression existsRule(QStringLiteral(R"(^exists\s+(\S+)$)"));
    static const QRegularExpression jsonRule(QStringLiteral(R"(^json\s+(\S+)\s*=\s*(.+)$)"));
    for (auto line : lines) {
        line = line.trimmed();
        if (line.startsWith('!'))
            line = line.mid(1).trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;

        QString label = QStringLiteral("Некорректная проверка");
        bool passed = false;
        auto match = statusRule.match(line);
        if (match.hasMatch()) {
            label = QStringLiteral("HTTP-статус");
            passed = status == match.captured(1).toInt();
        } else if ((match = timeRule.match(line)).hasMatch()) {
            label = QStringLiteral("Время ответа");
            passed = elapsed <= match.captured(1).toLongLong();
        } else {
            bool existsOnly = true;
            match = existsRule.match(line);
            if (!match.hasMatch()) {
                existsOnly = false;
                match = jsonRule.match(line);
            }
            if (match.hasMatch()) {
                label = existsOnly ? QStringLiteral("Поле JSON") : QStringLiteral("Значение JSON");
                if (!parsed) {
                    const auto json = QJsonDocument::fromJson(body);
                    if (json.isObject())
                        root = json.object();
                    else if (json.isArray())
                        root = json.array();
                    parsed = true;
                }
                const auto actual = jsonField(root, match.captured(1));
                if (existsOnly) {
                    passed = !actual.isUndefined();
                } else {
                    const auto text = match.captured(2);
                    const auto expected = QJsonDocument::fromJson("[" + text.toUtf8() + "]");
                    passed = !actual.isUndefined() &&
                        actual == (expected.isArray() ? expected.array().first() : QJsonValue(text));
                }
            }
        }
        results.append(QVariantMap{{"label", label}, {"passed", passed}});
    }
    return results;
}

} // namespace trace
