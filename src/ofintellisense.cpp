#include "ofintellisense.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

namespace
{
struct IntelliData
{
    bool loaded = false;
    QList<OFSuggestion> global;
    QHash<QString, QList<OFSuggestion>> files;
    // Keyword -> setting value candidates.  `settings` is keyed by file key;
    // `globalSettings` is the cross-file fallback used for files that have no
    // settings mapping of their own.
    QHash<QString, QHash<QString, QList<OFSuggestion>>> settings;
    QHash<QString, QList<OFSuggestion>> globalSettings;
};

QString kindForWord(const QString &word, const QString &fallback)
{
    if (word.startsWith(QLatin1Char('#')))
        return QStringLiteral("directive");
    if (word.startsWith(QLatin1Char('$')))
        return QStringLiteral("variable");
    return fallback;
}

void appendArray(const QJsonArray &array, const QString &kind, QList<OFSuggestion> &out)
{
    for (const QJsonValue &value : array) {
        const QString word = value.toString().trimmed();
        if (word.isEmpty())
            continue;
        out.append(OFSuggestion{ word, kindForWord(word, kind) });
    }
}

void readSection(const QJsonObject &object, QList<OFSuggestion> &out)
{
    appendArray(object.value(QStringLiteral("keys")).toArray(), QStringLiteral("key"), out);
    appendArray(object.value(QStringLiteral("values")).toArray(), QStringLiteral("value"), out);
}

// Read a { "<keyword>": { "values": [ { "t": text, "d": detail }, ... ] } }
// object into a keyword -> suggestions map.
void readSettings(const QJsonObject &object, QHash<QString, QList<OFSuggestion>> &out)
{
    for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
        const QJsonArray values =
            it.value().toObject().value(QStringLiteral("values")).toArray();
        QList<OFSuggestion> entries;
        QSet<QString> seen;
        for (const QJsonValue &value : values) {
            QString text;
            QString detail;
            if (value.isString()) {
                text = value.toString();
            } else {
                const QJsonObject item = value.toObject();
                text = item.value(QStringLiteral("t")).toString();
                detail = item.value(QStringLiteral("d")).toString();
            }
            text = text.trimmed();
            if (text.isEmpty() || seen.contains(text))
                continue;
            seen.insert(text);
            entries.append(OFSuggestion{ text, QStringLiteral("value"), detail.trimmed() });
        }
        const QString keyword = it.key().trimmed();
        if (!keyword.isEmpty() && !entries.isEmpty())
            out.insert(keyword, entries);
    }
}

// Read the nested "settings": { "<fileKey>": { "<keyword>": { "values": [...] } } }
// object into the file-keyed map used by valuesForKeyword().
void readFileSettings(const QJsonObject &object,
                      QHash<QString, QHash<QString, QList<OFSuggestion>>> &out)
{
    for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
        QHash<QString, QList<OFSuggestion>> keywordMap;
        readSettings(it.value().toObject(), keywordMap);
        if (!keywordMap.isEmpty())
            out.insert(it.key(), keywordMap);
    }
}

void loadIntelliData(IntelliData &data)
{
    data.loaded = true;
    QFile file(QStringLiteral(":/data/openfoam_intellisense.json"));
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        return;
    const QJsonObject root = doc.object();

    readSection(root.value(QStringLiteral("global")).toObject(), data.global);
    readFileSettings(root.value(QStringLiteral("settings")).toObject(), data.settings);
    readSettings(root.value(QStringLiteral("globalSettings")).toObject(),
                 data.globalSettings);

    const QJsonObject files = root.value(QStringLiteral("files")).toObject();
    for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
        QList<OFSuggestion> entries;
        readSection(it.value().toObject(), entries);
        data.files.insert(it.key(), entries);
    }
}

IntelliData &data()
{
    static IntelliData store;
    if (!store.loaded)
        loadIntelliData(store);
    return store;
}

// Map a case file path to an index key.  Region/variant suffixes such as
// U.air or controlDict.orig fall back to their base dictionary name; files
// such as alpha.water match their exact key first.
QString resolveFileKey(const QString &filePath, const IntelliData &store)
{
    const QString name = QFileInfo(filePath).fileName();
    if (name.isEmpty())
        return QString();
    if (store.files.contains(name))
        return name;

    const int dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot > 0) {
        const QString base = name.left(dot);
        if (store.files.contains(base))
            return base;
        // Region-qualified variants with a second suffix, e.g.
        // alpha.water.air -> alpha.water.
        const int dot2 = base.lastIndexOf(QLatin1Char('.'));
        if (dot2 > 0) {
            const QString base2 = base.left(dot2);
            if (store.files.contains(base2))
                return base2;
        }
    }
    return QString();
}

QList<OFSuggestion> basics()
{
    static const QList<OFSuggestion> words = {
        { QStringLiteral("FoamFile"), QStringLiteral("key") },
        { QStringLiteral("version"), QStringLiteral("key") },
        { QStringLiteral("format"), QStringLiteral("key") },
        { QStringLiteral("class"), QStringLiteral("key") },
        { QStringLiteral("object"), QStringLiteral("key") },
        { QStringLiteral("location"), QStringLiteral("key") },
        { QStringLiteral("note"), QStringLiteral("key") },
        { QStringLiteral("dimensions"), QStringLiteral("key") },
        { QStringLiteral("internalField"), QStringLiteral("key") },
        { QStringLiteral("boundaryField"), QStringLiteral("key") },
        { QStringLiteral("type"), QStringLiteral("key") },
        { QStringLiteral("value"), QStringLiteral("key") },
        { QStringLiteral("uniform"), QStringLiteral("value") },
        { QStringLiteral("nonuniform"), QStringLiteral("value") },
        { QStringLiteral("true"), QStringLiteral("value") },
        { QStringLiteral("false"), QStringLiteral("value") },
        { QStringLiteral("yes"), QStringLiteral("value") },
        { QStringLiteral("no"), QStringLiteral("value") },
        { QStringLiteral("on"), QStringLiteral("value") },
        { QStringLiteral("off"), QStringLiteral("value") },
        { QStringLiteral("default"), QStringLiteral("value") },
        { QStringLiteral("#include"), QStringLiteral("directive") },
        { QStringLiteral("#includeEtc"), QStringLiteral("directive") },
        { QStringLiteral("#includeIfPresent"), QStringLiteral("directive") },
        { QStringLiteral("#includeFunc"), QStringLiteral("directive") },
        { QStringLiteral("$FOAM_CASE"), QStringLiteral("variable") },
        { QStringLiteral("$FOAM_CASE/system"), QStringLiteral("variable") },
    };
    return words;
}

// Exact keyword lookup first, then a case-insensitive fallback.
const QList<OFSuggestion> *findKeywordValues(
    const QHash<QString, QList<OFSuggestion>> &map, const QString &keyword)
{
    const auto exact = map.constFind(keyword);
    if (exact != map.constEnd())
        return &exact.value();
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
        if (it.key().compare(keyword, Qt::CaseInsensitive) == 0)
            return &it.value();
    }
    return nullptr;
}

// valuesForKeyword() always returns value suggestions: non-empty, deduplicated
// by text, with the detail from the data and kind == "value".
QList<OFSuggestion> sanitizedValues(const QList<OFSuggestion> &source)
{
    QList<OFSuggestion> result;
    QSet<QString> seen;
    result.reserve(source.size());
    for (const OFSuggestion &entry : source) {
        const QString text = entry.text.trimmed();
        if (text.isEmpty() || seen.contains(text))
            continue;
        seen.insert(text);
        result.append(OFSuggestion{ text, QStringLiteral("value"), entry.detail.trimmed() });
    }
    return result;
}
}

QList<OFSuggestion> OFIntellisense::suggestionsForFile(const QString &filePath)
{
    const IntelliData &store = data();
    QList<OFSuggestion> result;
    QSet<QString> seen;

    auto appendEntries = [&](const QList<OFSuggestion> &entries) {
        for (const OFSuggestion &entry : entries) {
            if (entry.text.isEmpty() || seen.contains(entry.text))
                continue;
            seen.insert(entry.text);
            result.append(entry);
        }
    };

    const QString key = resolveFileKey(filePath, store);
    if (!key.isEmpty())
        appendEntries(store.files.value(key));
    appendEntries(store.global);
    appendEntries(basics());
    return result;
}

QList<OFSuggestion> OFIntellisense::valuesForKeyword(const QString &filePath,
                                                     const QString &keyword)
{
    const QString wanted = keyword.trimmed();
    if (wanted.isEmpty())
        return {};

    const IntelliData &store = data();
    const QString key = resolveFileKey(filePath, store);
    const auto fileIt = store.settings.constFind(key);
    if (fileIt != store.settings.constEnd()) {
        // The file has setting candidates of its own.  If this keyword is not
        // among them it simply has no candidates (numeric entries, unknown
        // keys, ...); never borrow another dictionary's values for it.
        const QList<OFSuggestion> *values = findKeywordValues(fileIt.value(), wanted);
        return values ? sanitizedValues(*values) : QList<OFSuggestion>();
    }

    // Unknown dictionary (or a known file without any settings mapping):
    // fall back to the cross-file aggregate.
    if (const QList<OFSuggestion> *values = findKeywordValues(store.globalSettings, wanted))
        return sanitizedValues(*values);
    return {};
}
