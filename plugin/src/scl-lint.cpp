// SPDX-License-Identifier: MIT
// Command line front end: scl-lint file.scl ...
// Output format "file:line:col: error: message" (understood by Kate's Build plugin and most IDEs).
#include "sclchecker.h"

#include <QCoreApplication>
#include <QFile>
#include <QTextStream>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    int errors = 0;
    const QStringList args = app.arguments().mid(1);
    if (args.isEmpty()) {
        QTextStream(stderr) << "usage: scl-lint FILE.scl...\n";
        return 2;
    }
    for (const QString &path : args) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            QTextStream(stderr) << path << ": cannot open\n";
            ++errors;
            continue;
        }
        const QString text = QString::fromUtf8(f.readAll());
        const auto diags = Scl::check(text);
        for (const auto &d : diags) {
            out << path << ':' << d.line + 1 << ':' << d.column + 1 << ": "
                << (d.severity == Scl::Diagnostic::Error ? "error" : "warning") << ": " << d.message << '\n';
            if (d.severity == Scl::Diagnostic::Error) {
                ++errors;
            }
        }
    }
    return errors ? 1 : 0;
}
