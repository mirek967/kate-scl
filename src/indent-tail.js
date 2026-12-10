
// ---------------------------------------------------------------------------
// KTextEditor indenter entry points
// ---------------------------------------------------------------------------

// Re-indent the current line when one of these is typed (last letter of
// END_IF, END_FOR, END_CASE, ELSE, ELSIF, THEN, DO, OF, BEGIN, UNTIL, ...).
// Letters: last letter of END_IF, END_FOR, END_CASE, ELSE, ELSIF, THEN, DO, OF, BEGIN, UNTIL...
// Separators: finish a word -> keywords and types are upper-cased while typing.
triggerCharacters = "FfRrEeTtNnKkLlOo) ;(,:=[\t";

// Set to false to switch off upper-casing while typing.
var SCL_AUTO_UPPERCASE = true;

var SCL_REINDENT_WORDS = makeSet(
    "END_IF END_CASE END_FOR END_WHILE END_REPEAT END_REGION END_VAR END_STRUCT " +
    "END_TYPE END_FUNCTION END_FUNCTION_BLOCK END_ORGANIZATION_BLOCK END_DATA_BLOCK " +
    "END_CONST END_LABEL ELSE ELSIF THEN DO OF BEGIN UNTIL");

// Upper-case keywords / types on `line` left of column `endCol`
// (strings, comments, region names, #locals, "symbols" are left alone).
function sclAutoUpper(line, endCol)
{
    if (!SCL_AUTO_UPPERCASE || line < 0) return;
    var st = { comment: null };
    for (var i = 0; i < line; i++) sclTokenize(document.line(i), st);
    if (st.comment !== null && st.comment !== "{") return;   // inside (* ... *)
    var text = document.line(line);
    var prefix = text.substring(0, endCol);
    var up = sclUpperLine(prefix, st);
    if (up === prefix || up.length !== prefix.length) return;
    // replace only the changed words, right to left (keeps the cursor in place)
    var j = prefix.length;
    while (j > 0) {
        if (up.charAt(j - 1) === prefix.charAt(j - 1)) { j--; continue; }
        var e = j;
        while (j > 0 && up.charAt(j - 1) !== prefix.charAt(j - 1)) j--;
        var a = j;
        while (a > 0 && /[A-Za-z0-9_]/.test(prefix.charAt(a - 1))) a--;
        while (e < prefix.length && /[A-Za-z0-9_]/.test(prefix.charAt(e))) e++;
        document.removeText(line, a, line, e);
        document.insertText(line, a, up.substring(a, e));
        j = a;
    }
}

function indent(line, indentWidth, ch)
{
    if (ch === "\n") {
        sclAutoUpper(line - 1, document.lineLength(line - 1));
    } else if (ch !== "" && !/[A-Za-z]/.test(ch)) {
        // a separator ends the word before it
        var c = view.cursorPosition();
        if (c.line === line) sclAutoUpper(line, Math.max(0, c.column - 1));
        if (ch !== ")") return -2;
    }
    if (ch !== "" && ch !== "\n") {
        // typed a trigger character: only act on a lone closing keyword / ")"
        var word = document.line(line).replace(/^\s+|\s+$/g, "").toUpperCase();
        var w = word.replace(/;$/, "");
        if (!(SCL_REINDENT_WORDS[w] || w === ")")) return -2;
    }
    var lines = [];
    for (var i = 0; i <= line; i++) lines.push(document.line(i));
    var res = sclComputeIndents(lines, indentWidth, line);
    var col = res[line];
    return col === undefined || col < 0 ? -1 : col;
}
