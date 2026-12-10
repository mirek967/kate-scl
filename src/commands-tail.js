
// ---------------------------------------------------------------------------
// Kate command entry points
// ---------------------------------------------------------------------------

function help(cmd)
{
    if (cmd === "sclFormat")
        return i18n("Re-indent SCL code and upper-case keywords (selection or whole document).");
    if (cmd === "sclUpperKeywords")
        return i18n("Upper-case SCL keywords (selection or whole document), leaving indentation alone.");
    return "";
}

function sclDocLines()
{
    var lines = [];
    for (var i = 0; i < document.lines(); i++) lines.push(document.line(i));
    return lines;
}

function sclTargetRange()
{
    if (view.hasSelection()) {
        var r = view.selection();
        var end = r.end.line;
        if (r.end.column === 0 && end > r.start.line) end--;
        return { from: r.start.line, to: end };
    }
    return { from: 0, to: document.lines() - 1 };
}

function sclApply(newLines, range)
{
    var cursor = view.cursorPosition();
    document.editBegin();
    for (var i = range.from; i <= range.to; i++) {
        var old = document.line(i);
        if (old !== newLines[i]) {
            document.removeText(new Range(i, 0, i, old.length));
            document.insertText(i, 0, newLines[i]);
        }
    }
    document.editEnd();
    view.setCursorPosition(cursor.line, Math.min(cursor.column, document.lineLength(cursor.line)));
}

function sclFormat()
{
    // 1) KEYWORDS -> upper case, 2) re-indent with the active indenter
    //    (the SCL indenter; uses Kate's own indent width / tabs settings).
    sclUpperKeywords();
    var r = sclTargetRange();
    document.editBegin();
    view.align(new Range(r.from, 0, r.to, document.lineLength(r.to)));
    document.editEnd();
}

function sclUpperKeywords()
{
    var lines = sclDocLines();
    var st = { comment: null };
    var out = [];
    for (var i = 0; i < lines.length; i++) {
        var inComment = st.comment !== null && st.comment !== "{";
        out.push(inComment ? lines[i] : sclUpperLine(lines[i], st));
    }
    sclApply(out, sclTargetRange());
}
