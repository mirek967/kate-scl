// SPDX-License-Identifier: MIT
#include "sclchecker.h"

#include <QHash>
#include <QRegularExpression>
#include <algorithm>
#include <optional>
#include <QSet>
#include <QStringList>

namespace Scl
{
namespace
{

// ---------------------------------------------------------------------------
// Tokens
// ---------------------------------------------------------------------------

enum class Kind {
    Word,   // identifier or keyword
    Value,  // number, 'string', "symbol", typed literal, %address
    Local,  // #name
    Member, // .name
    Sym,    // operator / punctuation
};

struct Token {
    Kind kind;
    QString text;
    QString upper;
    int line;
    int col;
    int len;
};

QSet<QString> wordSet(const char *words)
{
    QSet<QString> s;
    const auto list = QString::fromLatin1(words).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString &w : list) {
        s.insert(w);
    }
    return s;
}

const QSet<QString> &blockOpeners()
{
    static const auto s = wordSet("FUNCTION FUNCTION_BLOCK ORGANIZATION_BLOCK DATA_BLOCK TYPE");
    return s;
}
const QSet<QString> &sectionOpeners()
{
    static const auto s = wordSet("VAR VAR_INPUT VAR_OUTPUT VAR_IN_OUT VAR_TEMP VAR_STAT VAR_GLOBAL VAR_EXTERNAL CONST LABEL");
    return s;
}
const QSet<QString> &varModifiers()
{
    static const auto s = wordSet("CONSTANT RETAIN NON_RETAIN DB_SPECIFIC");
    return s;
}
// words acting as operators inside expressions / declarations
const QSet<QString> &operatorWords()
{
    static const auto s = wordSet("AND OR XOR MOD NOT TO BY OF ARRAY REF_TO AT");
    return s;
}
const QSet<QString> &valueWords()
{
    static const auto s = wordSet("TRUE FALSE NULL");
    return s;
}
const QSet<QString> &allKeywords()
{
    static const auto s = wordSet(
        "IF THEN ELSIF ELSE END_IF CASE OF END_CASE FOR TO BY DO END_FOR WHILE END_WHILE "
        "REPEAT UNTIL END_REPEAT EXIT CONTINUE RETURN GOTO REGION END_REGION "
        "FUNCTION END_FUNCTION FUNCTION_BLOCK END_FUNCTION_BLOCK ORGANIZATION_BLOCK "
        "END_ORGANIZATION_BLOCK DATA_BLOCK END_DATA_BLOCK TYPE END_TYPE STRUCT END_STRUCT "
        "VAR VAR_INPUT VAR_OUTPUT VAR_IN_OUT VAR_TEMP VAR_STAT VAR_GLOBAL VAR_EXTERNAL END_VAR "
        "CONST END_CONST LABEL END_LABEL BEGIN CONSTANT RETAIN NON_RETAIN DB_SPECIFIC "
        "AND OR XOR NOT MOD ARRAY REF_TO AT TRUE FALSE NULL");
    return s;
}
// names that are never reported as unknown identifiers
const QSet<QString> &knownNames()
{
    static const auto s = wordSet(
        "EN ENO OK BOOL BYTE WORD DWORD LWORD SINT INT DINT LINT USINT UINT UDINT ULINT REAL LREAL "
        "CHAR WCHAR STRING WSTRING TIME LTIME S5TIME DATE TIME_OF_DAY TOD LTOD DATE_AND_TIME DT LDT DTL "
        "TIMER COUNTER ANY POINTER VARIANT VOID DB_ANY BLOCK_FB BLOCK_FC BLOCK_DB BLOCK_SDB "
        "ABS SQR SQRT EXP EXPT LN LOG SIN COS TAN ASIN ACOS ATAN FRAC TRUNC ROUND CEIL FLOOR "
        "MIN MAX LIMIT SEL MUX SHL SHR ROL ROR SWAP LEN CONCAT LEFT RIGHT MID INSERT DELETE "
        "REPLACE FIND VAL_STRG STRG_VAL S_CONV TYPEOF TYPEOFELEMENTS IS_ARRAY "
        "IEC_TIMER IEC_COUNTER TON TOF TP CTU CTD CTUD R_TRIG F_TRIG");
    return s;
}

QString blockEndFor(const QString &opener)
{
    return QStringLiteral("END_") + opener;
}

// ---------------------------------------------------------------------------
// Tokenizer
// ---------------------------------------------------------------------------

class Tokenizer
{
public:
    Tokenizer(const QString &text, QList<Diagnostic> &diags)
        : m_lines(text.split(QLatin1Char('\n')))
        , m_diags(diags)
    {
    }

    QList<Token> run()
    {
        QList<Token> toks;
        enum { None, Paren, CStyle, Brace } comment = None;
        int commentLine = 0, commentCol = 0;

        for (int ln = 0; ln < m_lines.size(); ++ln) {
            QString line = m_lines[ln];
            if (line.endsWith(QLatin1Char('\r'))) {
                line.chop(1);
            }
            const int n = line.size();
            int i = 0;
            while (i < n) {
                if (comment != None) {
                    const QString close = comment == Paren ? QStringLiteral("*)") : comment == CStyle ? QStringLiteral("*/") : QStringLiteral("}");
                    const int j = line.indexOf(close, i);
                    if (j < 0) {
                        i = n;
                        break;
                    }
                    i = j + close.size();
                    comment = None;
                    continue;
                }
                const QChar c = line[i];
                const QChar c1 = i + 1 < n ? line[i + 1] : QChar();
                if (c.isSpace()) {
                    ++i;
                    continue;
                }
                if (c == QLatin1Char('/') && c1 == QLatin1Char('/')) {
                    break;
                }
                if ((c == QLatin1Char('(') && c1 == QLatin1Char('*')) || (c == QLatin1Char('/') && c1 == QLatin1Char('*'))) {
                    comment = c == QLatin1Char('(') ? Paren : CStyle;
                    commentLine = ln;
                    commentCol = i;
                    i += 2;
                    continue;
                }
                if (c == QLatin1Char('{')) {
                    comment = Brace;
                    commentLine = ln;
                    commentCol = i;
                    ++i;
                    continue;
                }
                if (c == QLatin1Char('\'') || c == QLatin1Char('"')) {
                    int k = i + 1;
                    bool closed = false;
                    while (k < n) {
                        if (c == QLatin1Char('\'') && line[k] == QLatin1Char('$')) {
                            k += 2;
                            continue;
                        }
                        if (line[k] == c) {
                            closed = true;
                            break;
                        }
                        ++k;
                    }
                    if (!closed) {
                        error(ln, i, n - i, c == QLatin1Char('\'') ? QStringLiteral("Unterminated string") : QStringLiteral("Unterminated quoted symbol"));
                        k = n - 1;
                    }
                    push(toks, Kind::Value, line.mid(i, k + 1 - i), ln, i);
                    i = k + 1;
                    continue;
                }
                if ((c == QLatin1Char('#') || (c == QLatin1Char('.') && c1 != QLatin1Char('.'))) && i + 1 < n && isIdentStart(c1)) {
                    int k = i + 1;
                    while (k < n && isIdentChar(line[k])) {
                        ++k;
                    }
                    push(toks, c == QLatin1Char('#') ? Kind::Local : Kind::Member, line.mid(i, k - i), ln, i);
                    i = k;
                    continue;
                }
                if (isIdentStart(c) || (c == QLatin1Char('%') && i + 1 < n && isIdentStart(c1))) {
                    int k = i + 1;
                    while (k < n && isIdentChar(line[k])) {
                        ++k;
                    }
                    bool literal = c == QLatin1Char('%');
                    // typed literal: T#5s, W#16#FF, DT#2020-01-01-12:00, STRING#'x'
                    while (k < n && line[k] == QLatin1Char('#')) {
                        literal = true;
                        ++k;
                        if (k < n && line[k] == QLatin1Char('\'')) {
                            const int e = line.indexOf(QLatin1Char('\''), k + 1);
                            k = e < 0 ? n : e + 1;
                            break;
                        }
                        while (k < n && (isIdentChar(line[k]) || QStringLiteral(".:+-").contains(line[k]))) {
                            ++k;
                        }
                    }
                    // absolute address bits: %I0.0, Q4.0, DB10.DBX0.0 handled as Word + '.' + number
                    push(toks, literal ? Kind::Value : Kind::Word, line.mid(i, k - i), ln, i);
                    if (!literal && toks.last().upper == QLatin1String("REGION")) {
                        i = n; // the rest of the line is the region name
                        break;
                    }
                    i = k;
                    continue;
                }
                if (c.isDigit()) {
                    int k = i + 1;
                    while (k < n && (line[k].isLetterOrNumber() || line[k] == QLatin1Char('_') || line[k] == QLatin1Char('#'))) {
                        ++k;
                    }
                    if (k + 1 < n && line[k] == QLatin1Char('.') && line[k + 1].isDigit()) {
                        ++k;
                        while (k < n && (line[k].isLetterOrNumber() || line[k] == QLatin1Char('_'))) {
                            ++k;
                        }
                    }
                    if (k < n && (line[k] == QLatin1Char('+') || line[k] == QLatin1Char('-')) && (line[k - 1] == QLatin1Char('e') || line[k - 1] == QLatin1Char('E'))) {
                        ++k;
                        while (k < n && line[k].isDigit()) {
                            ++k;
                        }
                    }
                    push(toks, Kind::Value, line.mid(i, k - i), ln, i);
                    i = k;
                    continue;
                }
                static const QStringList twoChar = {QStringLiteral(":="), QStringLiteral("?="), QStringLiteral("=>"), QStringLiteral("<>"), QStringLiteral("<="),
                                                    QStringLiteral(">="), QStringLiteral("**"), QStringLiteral(".."), QStringLiteral("+="), QStringLiteral("-="),
                                                    QStringLiteral("*="), QStringLiteral("/=")};
                const QString two = line.mid(i, 2);
                if (twoChar.contains(two)) {
                    push(toks, Kind::Sym, two, ln, i);
                    i += 2;
                } else {
                    push(toks, Kind::Sym, QString(c), ln, i);
                    ++i;
                }
            }
        }
        if (comment != None) {
            error(commentLine, commentCol, comment == Brace ? 1 : 2, comment == Brace ? QStringLiteral("Unterminated attribute block '{'") : QStringLiteral("Unterminated comment"));
        }
        return toks;
    }

private:
    static bool isIdentStart(QChar c)
    {
        return c.isLetter() || c == QLatin1Char('_');
    }
    static bool isIdentChar(QChar c)
    {
        return c.isLetterOrNumber() || c == QLatin1Char('_');
    }
    static void push(QList<Token> &toks, Kind k, const QString &text, int line, int col)
    {
        toks.append(Token{k, text, k == Kind::Word ? text.toUpper() : QString(), line, col, int(text.size())});
    }
    void error(int line, int col, int len, const QString &msg)
    {
        m_diags.append(Diagnostic{Diagnostic::Error, line, col, len, msg});
    }

    QStringList m_lines;
    QList<Diagnostic> &m_diags;
};

// ---------------------------------------------------------------------------
// Structure checker
// ---------------------------------------------------------------------------

enum class Frame { Block, Section, Struct, If, Case, For, While, Repeat, Region };

struct Open {
    Frame kind;
    Token tok;
    QString word; // opener keyword (FUNCTION, VAR_INPUT, IF ...)
    bool body = false; // Block: BEGIN seen
};

int editDistance(const QString &a, const QString &b)
{
    const int n = a.size(), m = b.size();
    QList<int> prev(m + 1), cur(m + 1);
    for (int j = 0; j <= m; ++j) {
        prev[j] = j;
    }
    for (int i = 1; i <= n; ++i) {
        cur[0] = i;
        for (int j = 1; j <= m; ++j) {
            const int cost = a[i - 1] == b[j - 1] ? 0 : 1;
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
        }
        std::swap(prev, cur);
    }
    return prev[m];
}

class Checker
{
public:
    Checker(const QList<Token> &toks, QList<Diagnostic> &diags)
        : t(toks)
        , d(diags)
    {
    }

    void run()
    {
        for (idx = 0; idx < t.size(); ++idx) {
            step(t[idx]);
        }
        if (pending) {
            missingHeaderEnd();
        }
        if (!stmt.isEmpty() && inStatements()) {
            missingSemicolon();
        }
        while (!stack.isEmpty()) {
            const Open o = stack.takeLast();
            err(o.tok, QStringLiteral("'%1' is never closed: missing %2").arg(o.word, closerName(o)));
        }
        if (!blockSeen && !t.isEmpty()) {
            // a bare statement list (e.g. a snippet) - nothing else to say
        }
    }

private:
    // ---- helpers --------------------------------------------------------------
    void err(const Token &tk, const QString &msg)
    {
        d.append(Diagnostic{Diagnostic::Error, tk.line, tk.col, tk.len, msg});
    }
    void warn(const Token &tk, const QString &msg)
    {
        d.append(Diagnostic{Diagnostic::Warning, tk.line, tk.col, tk.len, msg});
    }
    Open *top()
    {
        return stack.isEmpty() ? nullptr : &stack.last();
    }
    Open *block()
    {
        for (int i = stack.size() - 1; i >= 0; --i) {
            if (stack[i].kind == Frame::Block) {
                return &stack[i];
            }
        }
        return nullptr;
    }
    bool inStatements()
    {
        Open *o = top();
        if (!o) {
            return false;
        }
        if (o->kind == Frame::Block) {
            return o->body;
        }
        return o->kind != Frame::Section && o->kind != Frame::Struct;
    }
    bool inDeclarations()
    {
        Open *o = top();
        return o && (o->kind == Frame::Section || o->kind == Frame::Struct);
    }
    bool inHeader()
    {
        Open *o = top();
        return o && o->kind == Frame::Block && !o->body;
    }
    static QString closerName(const Open &o)
    {
        switch (o.kind) {
        case Frame::Block:
            return blockEndFor(o.word);
        case Frame::Section:
            return o.word == QLatin1String("CONST") ? QStringLiteral("END_CONST") : o.word == QLatin1String("LABEL") ? QStringLiteral("END_LABEL") : QStringLiteral("END_VAR");
        case Frame::Struct:
            return QStringLiteral("END_STRUCT");
        case Frame::If:
            return QStringLiteral("END_IF");
        case Frame::Case:
            return QStringLiteral("END_CASE");
        case Frame::For:
            return QStringLiteral("END_FOR");
        case Frame::While:
            return QStringLiteral("END_WHILE");
        case Frame::Repeat:
            return QStringLiteral("END_REPEAT");
        case Frame::Region:
            return QStringLiteral("END_REGION");
        }
        return QString();
    }
    static bool endsOperand(const Token &tk)
    {
        switch (tk.kind) {
        case Kind::Value:
        case Kind::Local:
        case Kind::Member:
            return true;
        case Kind::Sym:
            return tk.text == QLatin1String(")") || tk.text == QLatin1String("]") || tk.text == QLatin1String("^");
        case Kind::Word:
            if (valueWords().contains(tk.upper)) {
                return true;
            }
            if (tk.upper == QLatin1String("END_IF") || tk.upper == QLatin1String("END_CASE") || tk.upper == QLatin1String("END_FOR")
                || tk.upper == QLatin1String("END_WHILE") || tk.upper == QLatin1String("END_REPEAT") || tk.upper == QLatin1String("RETURN")
                || tk.upper == QLatin1String("EXIT") || tk.upper == QLatin1String("CONTINUE")) {
                return true;
            }
            return !allKeywords().contains(tk.upper);
        }
        return false;
    }
    static bool startsOperand(const Token &tk)
    {
        switch (tk.kind) {
        case Kind::Value:
        case Kind::Local:
            return true;
        case Kind::Word:
            return valueWords().contains(tk.upper) || tk.upper == QLatin1String("NOT") || !allKeywords().contains(tk.upper);
        default:
            return false;
        }
    }

    void missingSemicolon()
    {
        const Token last = stmt.last();
        d.append(Diagnostic{Diagnostic::Error, last.line, last.col + last.len, 1, QStringLiteral("Missing ';' after '%1'").arg(last.text)});
        if (inStatements()) {
            checkIdentifiers();
        }
        stmt.clear();
        brackets.clear();
        depth = 0;
    }
    // statement-level keyword / closer: the previous statement must be terminated
    void requireStatementEnd()
    {
        if (pending) {
            missingHeaderEnd();
        }
        if (!stmt.isEmpty()) {
            missingSemicolon();
        }
    }
    void missingHeaderEnd()
    {
        err(pending->tok, QStringLiteral("Missing %1 after %2 condition").arg(pendingEnd, pending->word));
        if (pending->kind != Frame::Block) { // Block used as "no frame" marker for ELSIF
            stack.append(*pending);
        }
        pending.reset();
        stmt.clear();
        depth = 0;
    }

    // pop up to (and including) the innermost frame accepted by `match`; report skipped frames
    template<typename F>
    bool closeFrame(const Token &tk, F match, const QString &what)
    {
        int i = stack.size() - 1;
        while (i >= 0 && !match(stack[i])) {
            --i;
        }
        if (i < 0) {
            err(tk, QStringLiteral("'%1' without matching %2").arg(tk.text.toUpper(), what));
            return false;
        }
        for (int k = stack.size() - 1; k > i; --k) {
            err(stack[k].tok, QStringLiteral("'%1' is not closed before '%2': missing %3").arg(stack[k].word, tk.text.toUpper(), closerName(stack[k])));
        }
        stack.resize(i);
        return true;
    }

    void declare(const QString &name)
    {
        if (Open *b = block()) {
            Q_UNUSED(b);
            declared.insert(name.toUpper(), name);
        }
    }

    // ---- main state machine ------------------------------------------------------
    void step(const Token &tk)
    {
        const QString &u = tk.upper;

        if (tk.kind == Kind::Word) {
            // --- program blocks
            if (blockOpeners().contains(u) && (stmt.isEmpty() || !inDeclarations())) {
                if (!stack.isEmpty()) {
                    for (int k = stack.size() - 1; k >= 0; --k) {
                        err(stack[k].tok, QStringLiteral("'%1' is not closed before '%2': missing %3").arg(stack[k].word, u, closerName(stack[k])));
                    }
                    stack.clear();
                }
                pending.reset();
                stmt.clear();
                depth = 0;
                declared.clear();
                labels.clear();
                blockSeen = true;
                stack.append(Open{Frame::Block, tk, u});
                // block name: FUNCTION "Name" / FUNCTION FC10 -> return value #Name
                if (u == QLatin1String("FUNCTION") && idx + 1 < t.size()) {
                    QString name = t[idx + 1].text;
                    if (name.startsWith(QLatin1Char('"'))) {
                        name = name.mid(1, name.size() - 2);
                    }
                    declare(name);
                }
                return;
            }
            if (blockEndFor(u.mid(4)) == u && blockOpeners().contains(u.mid(4))) {
                // END_FUNCTION, END_FUNCTION_BLOCK, END_ORGANIZATION_BLOCK, END_DATA_BLOCK, END_TYPE
                if (inStatements()) {
                    requireStatementEnd();
                }
                stmt.clear();
                depth = 0;
                const QString opener = u.mid(4);
                Open *b = block();
                if (b && b->word != opener) {
                    err(tk, QStringLiteral("'%1' closes '%2' (line %3); expected %4").arg(u, b->word).arg(b->tok.line + 1).arg(blockEndFor(b->word)));
                }
                if (b && !b->body && b->word != QLatin1String("TYPE")) {
                    err(tk, QStringLiteral("Missing BEGIN in %1").arg(b->word));
                }
                closeFrame(tk, [](const Open &o) { return o.kind == Frame::Block; }, QStringLiteral("block"));
                return;
            }
            // --- declaration sections
            if (sectionOpeners().contains(u) && !inStatements()) {
                if (inDeclarations()) {
                    Open *o = top();
                    err(o->tok, QStringLiteral("'%1' is not closed before '%2': missing %3").arg(o->word, u, closerName(*o)));
                    while (inDeclarations()) {
                        stack.removeLast();
                    }
                } else if (!inHeader()) {
                    err(tk, QStringLiteral("'%1' outside of a block").arg(u));
                }
                stmt.clear();
                stack.append(Open{Frame::Section, tk, u});
                sectionStart = true;
                return;
            }
            if (sectionStart && varModifiers().contains(u)) {
                return; // VAR CONSTANT / VAR RETAIN ...
            }
            sectionStart = false;
            if (u == QLatin1String("END_VAR") || u == QLatin1String("END_CONST") || u == QLatin1String("END_LABEL")) {
                if (!stmt.isEmpty() && top() && top()->kind == Frame::Section) {
                    missingSemicolon();
                }
                stmt.clear();
                closeFrame(tk, [](const Open &o) { return o.kind == Frame::Section; }, QStringLiteral("VAR/CONST/LABEL section"));
                return;
            }
            if (u == QLatin1String("STRUCT")) {
                if (inStatements()) {
                    err(tk, QStringLiteral("STRUCT inside statements"));
                    return;
                }
                stack.append(Open{Frame::Struct, tk, u});
                stmt.clear();
                return;
            }
            if (u == QLatin1String("END_STRUCT")) {
                if (!stmt.isEmpty() && top() && top()->kind == Frame::Struct) {
                    missingSemicolon();
                }
                stmt.clear();
                closeFrame(tk, [](const Open &o) { return o.kind == Frame::Struct; }, QStringLiteral("STRUCT"));
                return;
            }
            if (u == QLatin1String("BEGIN")) {
                while (inDeclarations()) {
                    Open o = stack.takeLast();
                    err(o.tok, QStringLiteral("'%1' is not closed before BEGIN: missing %2").arg(o.word, closerName(o)));
                }
                Open *o = top();
                if (o && o->kind == Frame::Block && !o->body) {
                    o->body = true;
                } else if (o && o->kind == Frame::Block) {
                    err(tk, QStringLiteral("Duplicate BEGIN"));
                } else {
                    err(tk, QStringLiteral("Unexpected BEGIN"));
                }
                stmt.clear();
                return;
            }

            // --- statements
            static const QSet<QString> stmtKeywords = wordSet("IF CASE FOR WHILE REPEAT REGION RETURN EXIT CONTINUE GOTO ELSIF ELSE UNTIL "
                                                             "END_IF END_CASE END_FOR END_WHILE END_REPEAT END_REGION THEN DO");
            if (stmtKeywords.contains(u) || (u == QLatin1String("OF") && pending)) {
                if (!inStatements()) {
                    if (u == QLatin1String("DO") || u == QLatin1String("THEN") || u == QLatin1String("OF")) {
                        // fall through to generic handling below (e.g. ARRAY .. OF)
                    } else {
                        err(tk, inHeader() || inDeclarations() ? QStringLiteral("Statement before BEGIN") : QStringLiteral("Statement outside of a block"));
                        return;
                    }
                } else {
                    statementKeyword(tk);
                    return;
                }
            }
        }

        // --- top level garbage
        if (stack.isEmpty()) {
            if (!(tk.kind == Kind::Sym && tk.text == QLatin1String(";"))) {
                if (lastGarbageLine != tk.line) {
                    err(tk, QStringLiteral("Unexpected '%1' outside of a block").arg(tk.text));
                }
                lastGarbageLine = tk.line;
            }
            return;
        }
        if (inHeader()) {
            return; // block attributes: TITLE = ..., VERSION : ..., instance DB type ...
        }

        // --- generic tokens inside declarations / statements
        if (tk.kind == Kind::Sym) {
            const QString &s = tk.text;
            if (s == QLatin1String(";")) {
                if (depth > 0) {
                    err(tk, QStringLiteral("Missing ')' or ']' before ';'"));
                }
                if (pending) {
                    missingHeaderEnd();
                }
                endStatement();
                return;
            }
            if (s == QLatin1String("(") || s == QLatin1String("[")) {
                brackets.append(tk);
                ++depth;
            } else if (s == QLatin1String(")") || s == QLatin1String("]")) {
                if (depth == 0) {
                    err(tk, QStringLiteral("Unmatched '%1'").arg(s));
                } else {
                    const Token open = brackets.takeLast();
                    --depth;
                    if ((open.text == QLatin1String("(")) != (s == QLatin1String(")"))) {
                        err(tk, QStringLiteral("'%1' does not match '%2' on line %3").arg(s, open.text).arg(open.line + 1));
                    }
                }
            } else if (s == QLatin1String(":") && depth == 0) {
                if (inDeclarations()) {
                    // name, name2 : type
                    for (const Token &n : std::as_const(stmt)) {
                        if (n.kind == Kind::Word) {
                            declare(n.text);
                        }
                    }
                } else if (inStatements() && !stmtHasAssign()) {
                    // CASE selector "1..5:" or jump label "Label:"
                    if (stmt.size() == 1 && stmt.first().kind == Kind::Word) {
                        labels.insert(stmt.first().upper);
                    }
                    stmt.clear();
                    return;
                }
            } else if (s == QLatin1String(":=") && inDeclarations() && top()->word == QLatin1String("CONST") && stmt.size() == 1) {
                declare(stmt.first().text);
            }
            stmt.append(tk);
            return;
        }

        // operand / word
        if (!stmt.isEmpty() && endsOperand(stmt.last()) && startsOperand(tk)) {
            if (stmt.last().line != tk.line) {
                missingSemicolon();
            }
        }
        if (inDeclarations() && top()->word == QLatin1String("LABEL") && tk.kind == Kind::Word) {
            labels.insert(tk.upper);
        }
        stmt.append(tk);
    }

    bool stmtHasAssign() const
    {
        for (const Token &x : stmt) {
            if (x.kind == Kind::Sym && (x.text == QLatin1String(":=") || x.text == QLatin1String("?=") || x.text.endsWith(QLatin1Char('=')) || x.text == QLatin1String("("))) {
                return true;
            }
        }
        return false;
    }

    void endStatement()
    {
        if (inStatements()) {
            checkIdentifiers();
        }
        stmt.clear();
        brackets.clear();
        depth = 0;
    }

    void statementKeyword(const Token &tk)
    {
        const QString &u = tk.upper;
        Open *o = top();

        if (u == QLatin1String("THEN") || u == QLatin1String("DO") || u == QLatin1String("OF")) {
            if (!pending || pendingEnd != u) {
                err(tk, QStringLiteral("'%1' without %2").arg(u, u == QLatin1String("THEN") ? QStringLiteral("IF/ELSIF") : u == QLatin1String("DO") ? QStringLiteral("FOR/WHILE") : QStringLiteral("CASE")));
                return;
            }
            if (depth > 0) {
                err(brackets.last(), QStringLiteral("Unclosed '%1'").arg(brackets.last().text));
            }
            checkIdentifiers();
            if (pending->kind != Frame::Block) {
                stack.append(*pending);
            }
            pending.reset();
            stmt.clear();
            brackets.clear();
            depth = 0;
            return;
        }

        if (u == QLatin1String("END_REPEAT") && !stmt.isEmpty() && stmt.first().upper == QLatin1String("UNTIL")) {
            checkIdentifiers();
            stmt.clear();
            brackets.clear();
            depth = 0;
        }
        requireStatementEnd();
        o = top();

        if (u == QLatin1String("IF") || u == QLatin1String("CASE") || u == QLatin1String("FOR") || u == QLatin1String("WHILE")) {
            const Frame k = u == QLatin1String("IF") ? Frame::If : u == QLatin1String("CASE") ? Frame::Case : u == QLatin1String("FOR") ? Frame::For : Frame::While;
            pending = Open{k, tk, u};
            pendingEnd = u == QLatin1String("IF") ? QStringLiteral("THEN") : u == QLatin1String("CASE") ? QStringLiteral("OF") : QStringLiteral("DO");
            stmt.append(tk);
            return;
        }
        if (u == QLatin1String("ELSIF")) {
            if (!o || o->kind != Frame::If) {
                err(tk, QStringLiteral("ELSIF without IF"));
            }
            pending = Open{Frame::Block, tk, u}; // no new frame
            pendingEnd = QStringLiteral("THEN");
            stmt.append(tk);
            return;
        }
        if (u == QLatin1String("ELSE")) {
            if (!o || (o->kind != Frame::If && o->kind != Frame::Case)) {
                err(tk, QStringLiteral("ELSE without IF or CASE"));
            }
            return;
        }
        if (u == QLatin1String("REPEAT") || u == QLatin1String("REGION")) {
            stack.append(Open{u == QLatin1String("REPEAT") ? Frame::Repeat : Frame::Region, tk, u});
            return;
        }
        if (u == QLatin1String("UNTIL")) {
            if (!o || o->kind != Frame::Repeat) {
                err(tk, QStringLiteral("UNTIL without REPEAT"));
            } else {
                o->body = true; // UNTIL seen
            }
            stmt.append(tk);
            return;
        }
        if (u == QLatin1String("RETURN") || u == QLatin1String("EXIT") || u == QLatin1String("CONTINUE") || u == QLatin1String("GOTO")) {
            stmt.append(tk);
            return;
        }
        // END_IF, END_CASE, END_FOR, END_WHILE, END_REPEAT(v5 alias), END_REGION
        static const QHash<QString, Frame> closers = {
            {QStringLiteral("END_IF"), Frame::If},
            {QStringLiteral("END_CASE"), Frame::Case},
            {QStringLiteral("END_FOR"), Frame::For},
            {QStringLiteral("END_WHILE"), Frame::While},
            {QStringLiteral("END_REPEAT"), Frame::Repeat},
            {QStringLiteral("END_REGION"), Frame::Region},
        };
        if (closers.contains(u)) {
            const Frame want = closers.value(u);
            if (want == Frame::Repeat && o && o->kind == Frame::Repeat && !o->body) {
                err(tk, QStringLiteral("Missing UNTIL <condition> before END_REPEAT"));
            }
            closeFrame(tk, [want](const Open &f) { return f.kind == want; }, u.mid(4));
            if (want != Frame::Region) {
                stmt.append(tk); // END_IF etc. must be followed by ';'
            }
        }
    }

    // ---- identifier checks (on a finished statement) ----------------------------
    void checkIdentifiers()
    {
        for (int i = 0; i < stmt.size(); ++i) {
            const Token &x = stmt[i];
            if (x.kind == Kind::Local) {
                const QString name = x.text.mid(1);
                if (!declared.contains(name.toUpper())) {
                    QString msg = QStringLiteral("Undeclared local variable '%1'").arg(x.text);
                    const QString s = suggest(name);
                    if (!s.isEmpty()) {
                        msg += QStringLiteral(" (did you mean '#%1'?)").arg(s);
                    }
                    warn(x, msg);
                }
            } else if (x.kind == Kind::Word && !allKeywords().contains(x.upper) && !knownNames().contains(x.upper)) {
                const Token *next = i + 1 < stmt.size() ? &stmt[i + 1] : nullptr;
                if (next && next->kind == Kind::Sym && (next->text == QLatin1String("(") || next->text == QLatin1String("=>")
                                                        || (next->text == QLatin1String(":=") && i > 0 && stmt[i - 1].kind == Kind::Sym
                                                            && (stmt[i - 1].text == QLatin1String("(") || stmt[i - 1].text == QLatin1String(","))))) {
                    continue; // call, or formal parameter name
                }
                static const QRegularExpression absolute(QStringLiteral("^(DB|DI|FB|FC|OB|UDT|SFB|SFC|SDB|[TCZ]|[IQEAM][BWDX]?|P[IQEA][BWD])[0-9]+$"));
                if (x.upper.contains(QLatin1String("_TO_")) || declared.contains(x.upper) || labels.contains(x.upper)
                    || absolute.match(x.upper).hasMatch()) {
                    continue;
                }
                const QString s = suggest(x.text);
                if (!s.isEmpty()) {
                    warn(x, QStringLiteral("Unknown identifier '%1' (did you mean '%2'?)").arg(x.text, s));
                }
            }
        }
    }

    QString suggest(const QString &name) const
    {
        if (name.size() < 4) {
            return QString();
        }
        const QString up = name.toUpper();
        QString best;
        int bestD = 3;
        for (auto it = declared.cbegin(); it != declared.cend(); ++it) {
            const int dist = editDistance(up, it.key());
            if (dist < bestD) {
                bestD = dist;
                best = it.value();
            }
        }
        return bestD <= (name.size() >= 8 ? 2 : 1) ? best : QString();
    }

    const QList<Token> &t;
    QList<Diagnostic> &d;
    int idx = 0;
    QList<Open> stack;
    std::optional<Open> pending;
    QString pendingEnd;
    QList<Token> stmt;
    QList<Token> brackets;
    int depth = 0;
    bool sectionStart = false;
    bool blockSeen = false;
    int lastGarbageLine = -1;
    QHash<QString, QString> declared; // UPPER -> as written
    QSet<QString> labels;
};

} // namespace

QList<Diagnostic> check(const QString &text)
{
    QList<Diagnostic> diags;
    Tokenizer tz(text, diags);
    const QList<Token> toks = tz.run();
    Checker ck(toks, diags);
    ck.run();
    std::sort(diags.begin(), diags.end(), [](const Diagnostic &a, const Diagnostic &b) {
        return a.line != b.line ? a.line < b.line : a.column < b.column;
    });
    return diags;
}

} // namespace Scl
