#include "request.h"

#include <QUrlQuery>

namespace trace {
namespace {

QStringList commandWords(const QString &command, QString &error)
{
    QStringList words;
    QString word;
    QChar quote;
    bool started = false;
    for (qsizetype i = 0; i < command.size(); ++i) {
        const auto character = command.at(i);
        if (character == '\\' && quote != '\'') {
            if (i + 1 == command.size()) {
                error = QStringLiteral("Команда cURL обрывается после обратной косой черты.");
                return {};
            }
            const auto next = command.at(i + 1);
            if (next == '\n' || (next == '\r' && i + 2 < command.size() && command.at(i + 2) == '\n')) {
                i += next == '\r' ? 2 : 1;
                continue;
            }
            if (quote.isNull() || next == '"' || next == '\\' || next == '$') {
                word += next;
                started = true;
                ++i;
                continue;
            }
        }
        if (!quote.isNull()) {
            if (character == quote)
                quote = QChar();
            else
                word += character;
        } else if (character.isSpace()) {
            if (started) {
                words.append(word);
                word.clear();
                started = false;
            }
        } else if (character == '"' || character == '\'') {
            quote = character;
            started = true;
        } else {
            word += character;
            started = true;
        }
    }
    if (!quote.isNull()) {
        error = QStringLiteral("В команде cURL не закрыты кавычки.");
        return {};
    }
    if (started)
        words.append(word);
    return words;
}

} // namespace

CurlImport importCurl(const QString &command)
{
    QString error;
    const auto words = commandWords(command, error);
    if (!error.isEmpty())
        return {{}, error};
    if (words.isEmpty() || (words.first() != "curl" && words.first() != "curl.exe"))
        return {{}, QStringLiteral("Вставьте команду, начинающуюся с curl.")};

    auto draft = newDraft();
    draft["redirects"] = false;
    QString url;
    QString method;
    QStringList headers, data, multipart, cookies;
    QString binaryFile;
    bool asQuery = false;
    bool json = false;
    const auto takeUrl = [&](const QString &value) {
        if (!url.isEmpty())
            error = QStringLiteral("Trace импортирует один URL за раз.");
        else
            url = value;
    };

    for (qsizetype i = 1; i < words.size() && error.isEmpty(); ++i) {
        auto option = words.at(i);
        if (option == "-L" || option == "--location") { draft["redirects"] = true; continue; }
        if (option == "-I" || option == "--head") { method = "HEAD"; continue; }
        if (option == "-G" || option == "--get") { asQuery = true; continue; }
        if (option == "-s" || option == "--silent" || option == "-S" || option == "--show-error"
            || option == "--compressed" || option == "--fail")
            continue;
        if (!option.startsWith('-')) {
            takeUrl(option);
            continue;
        }

        QString inlineValue;
        bool hasInline = false;
        if (option.startsWith("--")) {
            const auto equal = option.indexOf('=');
            if (equal > 0) {
                inlineValue = option.mid(equal + 1);
                option.truncate(equal);
                hasInline = true;
            }
        } else if (option.size() > 2 && QStringLiteral("XHdFubAem").contains(option.at(1))) {
            inlineValue = option.mid(2);
            option.truncate(2);
            hasInline = true;
        }
        const auto argument = [&]() {
            if (hasInline)
                return inlineValue;
            if (++i < words.size())
                return words.at(i);
            error = QStringLiteral("Для параметра cURL не указано значение.");
            return QString{};
        };

        if (option == "--url") {
            takeUrl(argument());
        } else if (option == "-X" || option == "--request") {
            method = argument().toUpper();
        } else if (option == "-H" || option == "--header") {
            const auto value = argument();
            if (!value.contains(':') || value.startsWith('@') || value.contains('\n') || value.contains('\r'))
                error = QStringLiteral("Импортируйте заголовок cURL в формате «Имя: значение».");
            else
                headers.append(value);
        } else if (option == "-A" || option == "--user-agent") {
            headers.append("User-Agent: " + argument());
        } else if (option == "-e" || option == "--referer") {
            headers.append("Referer: " + argument());
        } else if (option == "-d" || option == "--data" || option == "--data-raw" ||
                   option == "--data-ascii" || option == "--data-binary" || option == "--json") {
            const auto value = argument();
            if (option != "--data-raw" && value.startsWith('@')) {
                if (option == "--data-binary" && value != "@-")
                    binaryFile = value.mid(1);
                else
                    error = QStringLiteral("Указание файла через @ поддерживается для --data-binary.");
            } else {
                data.append(value);
                json |= option == "--json";
            }
        } else if (option == "-F" || option == "--form") {
            auto part = argument();
            if (!part.contains('=') || part.contains('\n') || part.contains('\r') || part.contains(";type=") || part.contains('<'))
                error = QStringLiteral("Поддерживаются поля form-data вида имя=значение или имя=@файл.");
            else
                multipart.append(part);
        } else if (option == "-u" || option == "--user") {
            const auto value = argument();
            const auto colon = value.indexOf(':');
            if (colon < 0) {
                error = QStringLiteral("Для Basic Auth укажите имя и пароль через двоеточие.");
            } else {
                draft["authKind"] = int(AuthKind::Basic);
                draft["authUser"] = value.left(colon);
                draft["authSecret"] = value.mid(colon + 1);
            }
        } else if (option == "--oauth2-bearer") {
            draft["authKind"] = int(AuthKind::Bearer);
            draft["authSecret"] = argument();
        } else if (option == "-b" || option == "--cookie") {
            const auto value = argument();
            if (!value.contains('=') || value.contains('\n') || value.contains('\r'))
                error = QStringLiteral("Импортируйте cookies как пары имя=значение.");
            else
                cookies += value.split(';', Qt::SkipEmptyParts);
        } else if (option == "-m" || option == "--max-time") {
            bool valid = false;
            const auto seconds = argument().toDouble(&valid);
            if (!valid || !(seconds > 0 && seconds <= 600))
                error = QStringLiteral("Таймаут cURL должен быть от 0 до 600 секунд.");
            else
                draft["timeout"] = qMax(1, qRound(seconds * 1000));
        } else if (option == "-k" || option == "--insecure") {
            error = QStringLiteral("Trace всегда проверяет TLS. Уберите параметр --insecure.");
        } else {
            error = QStringLiteral("Команда содержит неподдерживаемый параметр cURL.");
        }
    }
    if (!error.isEmpty())
        return {{}, error};
    if (url.isEmpty())
        return {{}, QStringLiteral("В команде cURL нет URL.")};

    const int bodySources = int(!data.isEmpty()) + int(!multipart.isEmpty()) + int(!binaryFile.isEmpty());
    if (bodySources > 1 || (asQuery && (!multipart.isEmpty() || !binaryFile.isEmpty() || json)))
        return {{}, QStringLiteral("Эти способы передачи тела cURL нельзя сочетать.")};
    if (method.isEmpty())
        method = asQuery || bodySources == 0 ? "GET" : "POST";
    static const QStringList methods = {"GET", "POST", "PUT", "PATCH", "DELETE", "HEAD", "OPTIONS"};
    if (!methods.contains(method))
        return {{}, QStringLiteral("Метод HTTP не поддерживается.")};

    if (asQuery && !data.isEmpty()) {
        auto parsed = QUrl(url);
        auto query = parsed.query(QUrl::FullyEncoded);
        if (!query.isEmpty())
            query += '&';
        parsed.setQuery(query + data.join('&'), QUrl::TolerantMode);
        url = parsed.toString(QUrl::FullyEncoded);
    } else if (!binaryFile.isEmpty()) {
        draft["bodyKind"] = int(BodyKind::Binary);
        draft["bodyFile"] = binaryFile;
    } else if (!multipart.isEmpty()) {
        draft["bodyKind"] = int(BodyKind::Multipart);
        draft["body"] = multipart.join('\n');
    } else if (!data.isEmpty()) {
        draft["bodyKind"] = int(json ? BodyKind::Json : BodyKind::Text);
        draft["body"] = data.join(json ? QString() : QStringLiteral("&"));
        if (!json && !headers.join('\n').contains("content-type:", Qt::CaseInsensitive))
            headers.append("Content-Type: application/x-www-form-urlencoded");
    }

    draft["url"] = url;
    draft["method"] = method;
    draft["headers"] = headers.join('\n');
    draft["cookies"] = cookies.join('\n');
    return {draft, {}};
}

} // namespace trace
