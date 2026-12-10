// SPDX-License-Identifier: MIT
// Siemens SCL syntax checker (TIA Portal and STEP 7 v5.x). Depends on QtCore only.
#pragma once

#include <QList>
#include <QString>

namespace Scl
{

struct Diagnostic {
    enum Severity { Error, Warning };
    Severity severity = Error;
    int line = 0;   // 0-based
    int column = 0; // 0-based, in QChar units
    int length = 1;
    QString message;
};

/**
 * Check a complete SCL source text.
 * Reports: unbalanced / mismatched blocks (IF..END_IF, VAR..END_VAR, FUNCTION..END_FUNCTION,
 * REGION..END_REGION, ...), missing THEN / DO / OF / BEGIN, missing ';', unbalanced
 * parentheses, unterminated strings / comments / attributes, undeclared #locals and
 * likely misspelled identifiers.
 */
QList<Diagnostic> check(const QString &text);

}
