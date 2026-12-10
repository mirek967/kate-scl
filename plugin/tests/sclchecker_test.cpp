// SPDX-License-Identifier: MIT
#include "sclchecker.h"

#include <QDir>
#include <QFile>
#include <QTest>

using Scl::Diagnostic;

static QString fmt(const QList<Diagnostic> &ds)
{
    QStringList l;
    for (const auto &d : ds) {
        l << QStringLiteral("%1:%2 %3 %4").arg(d.line + 1).arg(d.column + 1).arg(d.severity == Diagnostic::Error ? QStringLiteral("E") : QStringLiteral("W"), d.message);
    }
    return l.join(QLatin1Char('\n'));
}

static QString wrap(const QString &body, const QString &vars = QString())
{
    return QStringLiteral("FUNCTION \"F\" : Void\nVERSION : 0.1\n   VAR_TEMP\n      a : Int;\n      b : Bool;\n      Ti_Counter : Int;\n%1   END_VAR\nBEGIN\n%2\nEND_FUNCTION\n")
        .arg(vars, body);
}

class SclCheckerTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    // every real-world sample (TIA + v5) must be clean
    void samplesAreClean_data()
    {
        QTest::addColumn<QString>("path");
        for (const QString &dir : {QStringLiteral("/samples"), QStringLiteral("/v5")}) {
            QDir d(QStringLiteral(SCL_TEST_DATA) + dir);
            for (const QString &f : d.entryList({QStringLiteral("*.scl")}, QDir::Files)) {
                QTest::newRow(qPrintable(f)) << d.filePath(f);
            }
        }
    }
    void samplesAreClean()
    {
        QFETCH(QString, path);
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const auto ds = Scl::check(QString::fromUtf8(f.readAll()));
        QVERIFY2(ds.isEmpty(), qPrintable(fmt(ds)));
    }

    void errors_data()
    {
        QTest::addColumn<QString>("src");
        QTest::addColumn<QString>("expect"); // substring of the formatted diagnostics

        QTest::newRow("missing END_IF") << wrap(QStringLiteral("IF #b THEN\n  #a := 1;\n")) << QStringLiteral("9:1 E 'IF' is not closed before 'END_FUNCTION': missing END_IF");
        QTest::newRow("END_FOR for IF") << wrap(QStringLiteral("IF #b THEN\n  #a := 1;\nEND_FOR;")) << QStringLiteral("'END_FOR' without matching FOR");
        QTest::newRow("missing semicolon") << wrap(QStringLiteral("#a := 1\n#b := TRUE;")) << QStringLiteral("9:8 E Missing ';' after '1'");
        QTest::newRow("missing ; before END_IF") << wrap(QStringLiteral("IF #b THEN\n  #a := 1\nEND_IF;")) << QStringLiteral("10:10 E Missing ';' after '1'");
        QTest::newRow("missing ; after END_IF") << wrap(QStringLiteral("IF #b THEN\n  #a := 1;\nEND_IF\n#a := 2;")) << QStringLiteral("Missing ';' after 'END_IF'");
        QTest::newRow("missing THEN") << wrap(QStringLiteral("IF #b\n  #a := 1;\nEND_IF;")) << QStringLiteral("Missing THEN after IF condition");
        QTest::newRow("missing DO") << wrap(QStringLiteral("FOR #a := 1 TO 5\n  #b := TRUE;\nEND_FOR;")) << QStringLiteral("Missing DO after FOR condition");
        QTest::newRow("missing END_VAR") << QStringLiteral("FUNCTION F : Void\nVAR_INPUT\n  a : Int;\nBEGIN\nEND_FUNCTION\n") << QStringLiteral("missing END_VAR");
        QTest::newRow("missing BEGIN") << QStringLiteral("FUNCTION F : Void\nVAR_INPUT\n  a : Int;\nEND_VAR\nEND_FUNCTION\n") << QStringLiteral("Missing BEGIN in FUNCTION");
        QTest::newRow("missing ; in VAR") << QStringLiteral("FUNCTION F : Void\nVAR_INPUT\n  a : Int\n  b : Int;\nEND_VAR\nBEGIN\nEND_FUNCTION\n") << QStringLiteral("3:10 E Missing ';' after 'Int'");
        QTest::newRow("wrong block end") << QStringLiteral("FUNCTION_BLOCK F\nBEGIN\nEND_FUNCTION\n") << QStringLiteral("expected END_FUNCTION_BLOCK");
        QTest::newRow("missing END_REGION") << wrap(QStringLiteral("REGION foo\n  #a := 1;\n")) << QStringLiteral("missing END_REGION");
        QTest::newRow("ELSE outside IF") << wrap(QStringLiteral("ELSE\n#a := 1;")) << QStringLiteral("ELSE without IF or CASE");
        QTest::newRow("unbalanced paren") << wrap(QStringLiteral("#a := (1 + 2;")) << QStringLiteral("Missing ')' or ']' before ';'");
        QTest::newRow("unterminated string") << wrap(QStringLiteral("#a := 'abc;")) << QStringLiteral("Unterminated string");
        QTest::newRow("unterminated comment") << wrap(QStringLiteral("(* abc\n#a := 1;")) << QStringLiteral("Unterminated comment");
        QTest::newRow("undeclared local") << wrap(QStringLiteral("#c := 1;")) << QStringLiteral("W Undeclared local variable '#c'");
        QTest::newRow("typo suggestion") << wrap(QStringLiteral("#Ti_Countr := 1;")) << QStringLiteral("did you mean '#Ti_Counter'?");
        QTest::newRow("v5 typo") << wrap(QStringLiteral("Ti_Countre := 1;")) << QStringLiteral("Unknown identifier 'Ti_Countre' (did you mean 'Ti_Counter'?)");
        QTest::newRow("REPEAT without UNTIL") << wrap(QStringLiteral("REPEAT\n #a := 1;\nEND_REPEAT;")) << QStringLiteral("Missing UNTIL");
        QTest::newRow("statement before BEGIN") << QStringLiteral("FUNCTION F : Void\nIF a THEN\nEND_IF;\nBEGIN\nEND_FUNCTION\n") << QStringLiteral("Statement before BEGIN");
        QTest::newRow("code outside block") << QStringLiteral("a := 1;\n") << QStringLiteral("outside of a block");
    }
    void errors()
    {
        QFETCH(QString, src);
        QFETCH(QString, expect);
        const QString got = fmt(Scl::check(src));
        QVERIFY2(got.contains(expect), qPrintable(QStringLiteral("expected: %1\ngot:\n%2").arg(expect, got)));
    }

    void validConstructs_data()
    {
        QTest::addColumn<QString>("src");
        QTest::newRow("chained assignment") << wrap(QStringLiteral("#a :=\n#Ti_Counter := 0;"));
        QTest::newRow("multiline IF") << wrap(QStringLiteral("IF #b\n   AND #a > 0\nTHEN\n  ;\nELSIF NOT #b THEN\n  #a := 2;\nELSE\n  #a := 3;\nEND_IF;"));
        QTest::newRow("CASE") << wrap(QStringLiteral("CASE #a OF\n  1..5, 7:\n    #b := TRUE;\n  \"Const\":\n    REGION x\n    END_REGION\n  ELSE\n    #b := FALSE;\nEND_CASE;"));
        QTest::newRow("REPEAT") << wrap(QStringLiteral("REPEAT\n  #a := #a + 1;\nUNTIL #a > 10\nEND_REPEAT;"));
        QTest::newRow("call over lines") << wrap(QStringLiteral("\"Fc\"(In1 := #a,\n     Out => #b);\n#a := MIN(IN1 := 1, IN2 := 2);"));
        QTest::newRow("typed literals") << wrap(QStringLiteral("#a := W#16#FF + INT#5 + LEN('x$'y');\n#b := T#1s500ms > T#1s;"));
        QTest::newRow("return value") << wrap(QStringLiteral("#F := 1;\nRETURN;"));
        QTest::newRow("WHILE/FOR/EXIT") << wrap(QStringLiteral("WHILE #b DO\n  FOR #a := 1 TO 10 BY 2 DO\n    EXIT;\n  END_FOR;\nEND_WHILE;"));
        QTest::newRow("struct in VAR") << wrap(QString(), QStringLiteral("      s : STRUCT\n         x : Int;\n      END_STRUCT;\n      arr : ARRAY[1..10] OF \"Udt\";\n"));
        QTest::newRow("TIA UDT") << QStringLiteral("TYPE \"Udt\"\nVERSION : 0.1\n   STRUCT\n      x : Int;\n   END_STRUCT;\n\nEND_TYPE\n");
        QTest::newRow("TIA DB") << QStringLiteral("DATA_BLOCK \"Db\"\n{ S7_Optimized_Access := 'TRUE' }\nVERSION : 0.1\nNON_RETAIN\n   VAR\n      x : Int;\n   END_VAR\n\nBEGIN\n   x := 5;\nEND_DATA_BLOCK\n");
        QTest::newRow("FB with VAR CONSTANT") << QStringLiteral("FUNCTION_BLOCK \"Fb\"\n   VAR CONSTANT\n      C : Int := 5;\n   END_VAR\nBEGIN\n   ;\nEND_FUNCTION_BLOCK\n");
    }
    void validConstructs()
    {
        QFETCH(QString, src);
        const auto ds = Scl::check(src);
        QVERIFY2(ds.isEmpty(), qPrintable(fmt(ds)));
    }
};

QTEST_GUILESS_MAIN(SclCheckerTest)
#include "sclchecker_test.moc"
