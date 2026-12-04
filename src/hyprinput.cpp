#include "hyprinput.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <optional>

namespace {
QString tr(const char *text) { return QCoreApplication::translate("HyprInput", text); }

struct Token {
    enum Type { Name, String, Number, Symbol };
    Type type;
    qsizetype start, end;
    QString text; // the name, the symbol, or a string's decoded value
};

bool isSymbol(const Token &token, const char *symbol) {
    return token.type == Token::Symbol && token.text == QLatin1String(symbol);
}
bool isName(const Token &token, const char *name) {
    return token.type == Token::Name && token.text == QLatin1String(name);
}

int lineAt(const QString &text, qsizetype offset) { return int(text.left(offset).count('\n')) + 1; }

// Lua's long brackets: [[ … ]], [==[ … ]==]. Returns the level, or -1.
int longBracketLevel(const QString &s, qsizetype i) {
    if (i >= s.size() || s[i] != '[')
        return -1;
    qsizetype j = i + 1;
    while (j < s.size() && s[j] == '=')
        ++j;
    return j < s.size() && s[j] == '[' ? int(j - i - 1) : -1;
}

// The offset just past the long bracket's close, or -1 if it never closes.
qsizetype skipLongBracket(const QString &s, qsizetype i, int level) {
    const QString close = ']' + QString(level, '=') + ']';
    const qsizetype at = s.indexOf(close, i + level + 2);
    return at < 0 ? -1 : at + close.size();
}

struct Lexed {
    QList<Token> tokens;
    QString error;
};

// Enough of Lua's lexer to find tables and fields while stepping over
// comments and strings, where a look-alike hl.device must not count.
Lexed lex(const QString &s) {
    Lexed out;
    auto fail = [&](qsizetype at, const QString &what) {
        out.error = tr("input.lua line %1: %2").arg(lineAt(s, at)).arg(what);
        return out;
    };
    qsizetype i = 0;
    const qsizetype n = s.size();
    while (i < n) {
        const QChar c = s[i];
        if (c.isSpace()) {
            ++i;
        } else if (c == '-' && i + 1 < n && s[i + 1] == '-') {
            const int level = longBracketLevel(s, i + 2);
            if (level >= 0) {
                const qsizetype end = skipLongBracket(s, i + 2, level);
                if (end < 0)
                    return fail(i, tr("a comment never ends."));
                i = end;
            } else {
                const qsizetype end = s.indexOf('\n', i);
                i = end < 0 ? n : end;
            }
        } else if (c == '"' || c == '\'') {
            QString value;
            qsizetype j = i + 1;
            for (; j < n && s[j] != c; ++j) {
                if (s[j] == '\n')
                    return fail(i, tr("a string never ends."));
                if (s[j] == '\\' && j + 1 < n) {
                    const QChar e = s[++j];
                    value += e == 'n' ? QChar('\n') : e == 't' ? QChar('\t') : e;
                } else {
                    value += s[j];
                }
            }
            if (j >= n)
                return fail(i, tr("a string never ends."));
            out.tokens.append({Token::String, i, j + 1, value});
            i = j + 1;
        } else if (const int level = longBracketLevel(s, i); level >= 0) {
            const qsizetype end = skipLongBracket(s, i, level);
            if (end < 0)
                return fail(i, tr("a string never ends."));
            out.tokens.append({Token::String, i, end, s.mid(i + level + 2, end - i - 2 * level - 4)});
            i = end;
        } else if (c.isLetter() || c == '_') {
            qsizetype j = i + 1;
            while (j < n && (s[j].isLetterOrNumber() || s[j] == '_'))
                ++j;
            out.tokens.append({Token::Name, i, j, s.mid(i, j - i)});
            i = j;
        } else if (c.isDigit() || (c == '.' && i + 1 < n && s[i + 1].isDigit())) {
            qsizetype j = i + 1;
            while (j < n && (s[j].isLetterOrNumber() || s[j] == '.' ||
                             ((s[j] == '+' || s[j] == '-') && QString("eEpP").contains(s[j - 1]))))
                ++j;
            out.tokens.append({Token::Number, i, j, s.mid(i, j - i)});
            i = j;
        } else {
            static const QStringList pairs{"...", "..", "==", "~=", "<=", ">=", "<<", ">>", "//", "::"};
            qsizetype length = 1;
            for (const auto &pair : pairs)
                if (s.mid(i, pair.size()) == pair) {
                    length = pair.size();
                    break;
                }
            out.tokens.append({Token::Symbol, i, i + length, s.mid(i, length)});
            i += length;
        }
    }
    return out;
}

struct Field {
    QString key;       // empty for positional and computed-key fields
    int first, last;   // the field's tokens
    int valueFirst;    // the value's tokens run valueFirst..last
    int separator;     // the , or ; after it, or -1
};

struct Table {
    int open = -1, close = -1;
    QList<Field> fields;

    const Field *field(const QString &key) const {
        const Field *found = nullptr;
        for (const auto &f : fields)
            if (f.key == key)
                found = &f; // Lua keeps the last of duplicate keys.
        return found;
    }
};

struct Block {
    InputEntry entry;
    Table table;
    const Field *accel = nullptr;
};

struct Parsed {
    QString text;
    QList<Token> tokens;
    QList<int> match; // each bracket's partner
    QString error;
    std::optional<Block> global;
    QList<Block> devices;
};

bool opens(const Token &t) { return isSymbol(t, "(") || isSymbol(t, "{") || isSymbol(t, "["); }
bool closes(const Token &t) { return isSymbol(t, ")") || isSymbol(t, "}") || isSymbol(t, "]"); }

Table readTable(const Parsed &p, int open) {
    Table table{open, p.match[open], {}};
    int j = open + 1;
    while (j < table.close) {
        const int first = j;
        int k = j;
        while (k < table.close && !isSymbol(p.tokens[k], ",") && !isSymbol(p.tokens[k], ";"))
            k = opens(p.tokens[k]) ? p.match[k] + 1 : k + 1;
        Field field{{}, first, k - 1, first, k < table.close ? k : -1};
        if (k - first >= 3 && p.tokens[first].type == Token::Name && isSymbol(p.tokens[first + 1], "=")) {
            field.key = p.tokens[first].text;
            field.valueFirst = first + 2;
        }
        if (k > first)
            table.fields.append(field);
        j = k + 1;
    }
    return table;
}

// The table passed to hl.<function>, as hl.f({ … }) or hl.f{ … }, at token i.
int callTable(const Parsed &p, int i, const char *function) {
    const auto &t = p.tokens;
    if (i + 3 >= t.size() || !isName(t[i], "hl") || !isSymbol(t[i + 1], ".") || !isName(t[i + 2], function))
        return -1;
    if (i > 0 && (isSymbol(t[i - 1], ".") || isSymbol(t[i - 1], ":")))
        return -1;
    if (isSymbol(t[i + 3], "{"))
        return i + 3;
    if (isSymbol(t[i + 3], "(") && i + 4 < t.size() && isSymbol(t[i + 4], "{"))
        return i + 4;
    return -1;
}

bool singleString(const Parsed &p, const Field &field) {
    return field.valueFirst == field.last && p.tokens[field.last].type == Token::String;
}

void readAccel(const Parsed &p, Block &block) {
    block.accel = block.table.field("accel_profile");
    if (!block.accel)
        return;
    if (!singleString(p, *block.accel)) {
        block.entry.editable = false;
        block.entry.problem = tr("Its accel_profile is computed rather than written out, so Glide leaves it alone (input.lua line %1).")
                                  .arg(lineAt(p.text, p.tokens[block.accel->first].start));
        return;
    }
    block.entry.hasAccelProfile = true;
    block.entry.accelProfile = p.tokens[block.accel->last].text;
}

Parsed parseText(const QString &text) {
    Parsed p;
    p.text = text;
    Lexed lexed = lex(text);
    if (!lexed.error.isEmpty()) {
        p.error = lexed.error;
        return p;
    }
    p.tokens = lexed.tokens;
    p.match.fill(-1, p.tokens.size());
    QList<int> stack;
    for (int i = 0; i < p.tokens.size(); ++i) {
        const Token &t = p.tokens[i];
        if (opens(t)) {
            stack.append(i);
        } else if (closes(t)) {
            static const QHash<QString, QString> pairs{{")", "("}, {"}", "{"}, {"]", "["}};
            if (stack.isEmpty() || p.tokens[stack.last()].text != pairs.value(t.text)) {
                p.error = tr("input.lua line %1: a bracket doesn't match.").arg(lineAt(text, t.start));
                return p;
            }
            p.match[i] = stack.last();
            p.match[stack.takeLast()] = i;
        }
    }
    if (!stack.isEmpty()) {
        p.error = tr("input.lua line %1: a bracket is never closed.").arg(lineAt(text, p.tokens[stack.last()].start));
        return p;
    }

    QHash<QString, int> deviceIndex;
    for (int i = 0; i < p.tokens.size(); ++i) {
        if (const int open = callTable(p, i, "config"); open >= 0) {
            const Table config = readTable(p, open);
            const Field *input = config.field("input");
            if (input && isSymbol(p.tokens[input->valueFirst], "{") && p.match[input->valueFirst] == input->last) {
                // A later hl.config overrides an earlier one, so the last input table is the one that counts.
                Block block;
                block.entry.kind = InputEntry::Global;
                block.table = readTable(p, input->valueFirst);
                p.global = block;
            }
        } else if (const int open = callTable(p, i, "device"); open >= 0) {
            Block block;
            block.entry.kind = InputEntry::Device;
            block.table = readTable(p, open);
            const Field *name = block.table.field("name");
            if (name && singleString(p, *name)) {
                block.entry.name = p.tokens[name->last].text;
            } else {
                block.entry.name = tr("Device block on line %1").arg(lineAt(text, p.tokens[i].start));
                block.entry.editable = false;
                block.entry.problem = tr("Its name isn't written out as a plain string, so Glide can't tell which device it is.");
            }
            p.devices.append(block);
            // A device configured twice ends up with the later block's settings.
            if (deviceIndex.contains(block.entry.name))
                p.devices.removeAt(deviceIndex.value(block.entry.name));
            deviceIndex.clear();
            for (int d = 0; d < p.devices.size(); ++d)
                deviceIndex.insert(p.devices[d].entry.name, d);
        }
    }
    // Field pointers into tables are only stable once the lists stop moving.
    if (p.global)
        readAccel(p, *p.global);
    for (auto &device : p.devices)
        if (device.entry.editable)
            readAccel(p, device);
    return p;
}

QString quoted(const QString &value) {
    QString escaped = value;
    escaped.replace('\\', "\\\\").replace('"', "\\\"");
    return '"' + escaped + '"';
}

Block *findBlock(Parsed &p, const QString &key) {
    if (key == InputEntry::globalKey())
        return p.global ? &*p.global : nullptr;
    for (auto &device : p.devices)
        if (device.entry.key() == key)
            return &device;
    return nullptr;
}

QString appended(const QString &text, const QString &block) {
    QString out = text;
    if (!out.isEmpty() && !out.endsWith('\n'))
        out += '\n';
    if (!out.isEmpty())
        out += '\n';
    return out + block;
}
}

QString InputEntry::key() const {
    return kind == Global ? globalKey() : deviceKey(name);
}

QList<InputEntry> HyprInput::parse(const QString &text) {
    const Parsed p = parseText(text);
    InputEntry global;
    if (!p.error.isEmpty()) {
        global.editable = false;
        global.problem = p.error;
        return {global};
    }
    QList<InputEntry> entries{p.global ? p.global->entry : global};
    for (const auto &device : p.devices)
        entries.append(device.entry);
    return entries;
}

QString HyprInput::setAccelProfile(const QString &text, const QString &key, const QString &value, QString *error) {
    Parsed p = parseText(text);
    if (!p.error.isEmpty()) {
        *error = p.error;
        return {};
    }
    const QString field = QStringLiteral("accel_profile = ") + quoted(value);
    Block *block = findBlock(p, key);
    if (!block) {
        if (key == InputEntry::globalKey())
            return appended(text, "hl.config({\n  input = {\n    " + field + ",\n  },\n})\n");
        const QString name = key.mid(InputEntry::deviceKey({}).size());
        return appended(text, "hl.device({\n  name = " + quoted(name) + ",\n  " + field + ",\n})\n");
    }
    if (!block->entry.editable) {
        *error = block->entry.problem;
        return {};
    }

    QString out = text;
    if (block->accel) {
        const Token &literal = p.tokens[block->accel->last];
        return out.replace(literal.start, literal.end - literal.start, quoted(value));
    }

    // A new field goes first in the table, on its own line when the table's
    // fields are on their own lines, indented like them.
    const Token &open = p.tokens[block->table.open];
    const Token &next = p.tokens[block->table.open + 1];
    if (block->table.open + 1 == block->table.close)
        return out.insert(open.end, ' ' + field + ' ');
    const qsizetype lineStart = text.lastIndexOf('\n', next.start - 1) + 1;
    if (lineStart > open.end) {
        const QString indent = text.mid(lineStart, next.start - lineStart);
        return out.insert(open.end, '\n' + indent + field + ',');
    }
    return out.insert(open.end, ' ' + field + ',');
}

QString HyprInput::removeAccelProfile(const QString &text, const QString &key, QString *error) {
    Parsed p = parseText(text);
    if (!p.error.isEmpty()) {
        *error = p.error;
        return {};
    }
    Block *block = findBlock(p, key);
    if (!block || (!block->accel && block->entry.editable))
        return text;
    if (!block->entry.editable) {
        *error = block->entry.problem;
        return {};
    }
    const qsizetype start = p.tokens[block->accel->first].start;
    const qsizetype end = p.tokens[block->accel->separator >= 0 ? block->accel->separator : block->accel->last].end;
    QString out = text;
    out.remove(start, end - start);

    // When the field had its own line, the line goes too.
    const qsizetype lineStart = out.lastIndexOf('\n', start - 1) + 1;
    qsizetype lineEnd = out.indexOf('\n', start);
    if (lineEnd < 0)
        lineEnd = out.size();
    if (out.mid(lineStart, lineEnd - lineStart).trimmed().isEmpty())
        out.remove(lineStart, std::min(lineEnd + 1, out.size()) - lineStart);
    return out;
}

QStringList HyprInput::pointerNames(const QByteArray &devicesJson) {
    QStringList names;
    for (const auto &mouse : QJsonDocument::fromJson(devicesJson).object().value("mice").toArray()) {
        const QString name = mouse.toObject().value("name").toString();
        if (!name.isEmpty() && !name.contains(QLatin1String("virtual"), Qt::CaseInsensitive) && !names.contains(name))
            names.append(name);
    }
    return names;
}

QList<InputEntry> HyprInput::withConnected(QList<InputEntry> entries, const QStringList &pointers) {
    QStringList configured;
    for (const auto &entry : entries)
        if (entry.kind != InputEntry::Global)
            configured.append(entry.name);
    for (const auto &name : pointers)
        if (!configured.contains(name)) {
            InputEntry entry;
            entry.kind = InputEntry::NewDevice;
            entry.name = name;
            entries.append(entry);
        }
    return entries;
}
