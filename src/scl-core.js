// ---------------------------------------------------------------------------
// SCL core: tokenizer, indentation engine and keyword case normalisation.
// Shared by the indentation script and the command script (concatenated at
// build time, see build.sh). Plain ES5/ES6 so it runs in Kate's QJSEngine.
// SPDX-License-Identifier: MIT
// ---------------------------------------------------------------------------

/* Configuration for "Format SCL": which word classes get upper-cased. */
var SCL_UPPERCASE_TYPES = true;      // Bool -> BOOL, Int -> INT ...
var SCL_UPPERCASE_FUNCTIONS = false; // len -> LEN ...

var SCL_KEYWORDS = makeSet(
    "IF THEN ELSIF ELSE END_IF CASE OF END_CASE FOR TO BY DO END_FOR WHILE END_WHILE " +
    "REPEAT UNTIL END_REPEAT EXIT CONTINUE RETURN GOTO REGION END_REGION " +
    "FUNCTION END_FUNCTION FUNCTION_BLOCK END_FUNCTION_BLOCK ORGANIZATION_BLOCK " +
    "END_ORGANIZATION_BLOCK DATA_BLOCK END_DATA_BLOCK TYPE END_TYPE STRUCT END_STRUCT " +
    "VAR VAR_INPUT VAR_OUTPUT VAR_IN_OUT VAR_TEMP VAR_STAT VAR_GLOBAL VAR_EXTERNAL END_VAR " +
    "CONST END_CONST LABEL END_LABEL BEGIN CONSTANT RETAIN NON_RETAIN DB_SPECIFIC " +
    "AND OR XOR NOT MOD ARRAY REF_TO TRUE FALSE NULL " +
    "KNOW_HOW_PROTECT UNLINKED READ_ONLY");

// Header properties: only upper-cased at the start of a line followed by ':' or '='.
var SCL_HEADER_WORDS = makeSet("TITLE VERSION AUTHOR FAMILY NAME CODE_VERSION1");

var SCL_TYPES = makeSet(
    "BOOL BYTE WORD DWORD LWORD SINT INT DINT LINT USINT UINT UDINT ULINT REAL LREAL " +
    "CHAR WCHAR STRING WSTRING TIME LTIME S5TIME DATE TIME_OF_DAY TOD LTOD DATE_AND_TIME " +
    "DT LDT DTL TIMER COUNTER ANY POINTER VARIANT VOID BLOCK_FB BLOCK_FC BLOCK_DB BLOCK_SDB DB_ANY " +
    "IEC_TIMER IEC_LTIMER IEC_COUNTER IEC_SCOUNTER IEC_DCOUNTER IEC_LCOUNTER IEC_UCOUNTER IEC_USCOUNTER " +
    "IEC_UDCOUNTER IEC_ULCOUNTER TON TOF TP TONR CTU CTD CTUD R_TRIG F_TRIG LTIME_OF_DAY");

var SCL_FUNCTIONS = makeSet(
    "ABS SQR SQRT EXP EXPT LN LOG SIN COS TAN ASIN ACOS ATAN FRAC TRUNC ROUND CEIL FLOOR " +
    "MIN MAX LIMIT SEL MUX SHL SHR ROL ROR SWAP LEN CONCAT LEFT RIGHT MID INSERT DELETE " +
    "REPLACE FIND MOVE_BLK FILL_BLK UMOVE_BLK UFILL_BLK");

function makeSet(words) {
    var s = {};
    words.split(/\s+/).forEach(function (w) { if (w) s[w] = true; });
    return s;
}

// Block structure ------------------------------------------------------------

var SCL_BLOCK_OPEN = makeSet("FUNCTION FUNCTION_BLOCK ORGANIZATION_BLOCK DATA_BLOCK TYPE");
var SCL_SECTION_OPEN = makeSet("VAR VAR_INPUT VAR_OUTPUT VAR_IN_OUT VAR_TEMP VAR_STAT VAR_GLOBAL VAR_EXTERNAL CONST LABEL");
var SCL_STMT_OPEN = makeSet("IF CASE FOR WHILE REPEAT REGION");
// closing keyword -> frame kinds it may close
var SCL_CLOSE = {
    END_FUNCTION: "block", END_FUNCTION_BLOCK: "block", END_ORGANIZATION_BLOCK: "block",
    END_DATA_BLOCK: "block", END_TYPE: "block",
    END_VAR: "section", END_CONST: "section", END_LABEL: "section",
    END_STRUCT: "STRUCT",
    END_IF: "IF", END_CASE: "CASE", END_FOR: "FOR", END_WHILE: "WHILE",
    END_REPEAT: "REPEAT", END_REGION: "REGION"
};
// header keyword -> keyword that ends the header
var SCL_HEADER_END = { IF: "THEN", ELSIF: "THEN", CASE: "OF", FOR: "DO", WHILE: "DO" };

/**
 * Tokenize one line. Strings, "symbols", #locals, numbers and .members become
 * value tokens; comments and attributes are dropped. `st` carries multi-line
 * comment / attribute state between lines and is updated in place.
 * Token: { t: 'w'|'v'|'s', v: text, u: UPPER(text), i: index in line, e: end index }
 */
function sclTokenize(line, st) {
    var toks = [];
    var i = 0, n = line.length, m;
    while (i < n) {
        if (st.comment) {
            var close = st.comment === "(*" ? "*)" : (st.comment === "/*" ? "*/" : "}");
            var j = line.indexOf(close, i);
            if (j < 0) return toks;
            i = j + close.length;
            st.comment = null;
            continue;
        }
        var c = line.charAt(i), c2 = line.substr(i, 2);
        if (c === " " || c === "\t") { i++; continue; }
        if (c2 === "//") break;
        if (c2 === "(*" || c2 === "/*") { st.comment = c2; i += 2; continue; }
        if (c === "{") { st.comment = "{"; i++; continue; }
        if (c === "'" || c === '"') {
            var k = i + 1;
            while (k < n) {
                var ch = line.charAt(k);
                if (c === "'" && ch === "$") { k += 2; continue; }
                if (ch === c) break;
                k++;
            }
            toks.push({ t: "v", v: line.substring(i, k + 1), u: "", i: i, e: k + 1 });
            i = k + 1;
            continue;
        }
        m = /^(?:#|\.)[A-Za-z_][A-Za-z0-9_]*/.exec(line.substr(i));
        if (m && !(c === "." && line.charAt(i + 1) === ".")) {
            toks.push({ t: "v", v: m[0], u: "", i: i, e: i + m[0].length });
            i += m[0].length;
            continue;
        }
        m = /^%?[A-Za-z_][A-Za-z0-9_]*(?:#[A-Za-z0-9_.:+\-]+)*(?:#'[^']*')?/.exec(line.substr(i));
        if (m) {
            var w = m[0];
            var isLiteral = w.indexOf("#") >= 0 || w.charAt(0) === "%";
            toks.push({ t: isLiteral ? "v" : "w", v: w, u: w.toUpperCase(), i: i, e: i + w.length });
            i += w.length;
            continue;
        }
        m = /^[0-9][0-9_]*(?:#[0-9A-Fa-f_]+)?(?:\.[0-9][0-9_]*)?(?:[eE][+-]?[0-9]+)?/.exec(line.substr(i));
        if (m) {
            toks.push({ t: "v", v: m[0], u: "", i: i, e: i + m[0].length });
            i += m[0].length;
            continue;
        }
        m = /^(?::=|\?=|=>|<>|<=|>=|\*\*|\.\.|[+\-*\/]=)/.exec(line.substr(i));
        var sym = m ? m[0] : c;
        toks.push({ t: "s", v: sym, u: sym, i: i, e: i + sym.length });
        i += sym.length;
    }
    return toks;
}

function sclFirstNonSpace(line) {
    var m = /\S/.exec(line);
    return m ? m.index : -1;
}

/**
 * Compute the wanted indentation (in columns) for every line in `lines`.
 * Returns an array; -1 means "leave this line alone" (inside block comments).
 * `upTo` (optional) stops after that line index.
 */
function sclComputeIndents(lines, width, upTo) {
    var res = [];
    var st = { comment: null };
    var stack = [];          // frames: { kind, col, body (block only), header }
    var parens = [];         // open parens: { align, base }
    var pending = null;      // header waiting for THEN/DO/OF: { end, col }
    var last = upTo === undefined ? lines.length - 1 : upTo;

    function top() { return stack.length ? stack[stack.length - 1] : null; }

    function stmtCol() {
        var f = top();
        if (!f) return 0;
        if (f.kind === "block") return f.body ? f.col + width : f.col;
        if (f.kind === "CASE") return f.col + 2 * width;
        return f.col + width;
    }

    for (var ln = 0; ln <= last && ln < lines.length; ln++) {
        var line = lines[ln];
        var wasInComment = st.comment !== null && st.comment !== "{";
        var fns = sclFirstNonSpace(line);
        var trimmed = fns < 0 ? "" : line.substring(fns);
        var toks = sclTokenize(trimmed, st);
        var first = toks.length ? toks[0] : null;
        var fu = first && first.t === "w" ? first.u : "";
        var f = top();
        var col;

        // ---- indentation of this line ------------------------------------
        if (wasInComment) {
            col = -1;
        } else if (parens.length) {
            var p = parens[parens.length - 1];
            col = (first && first.v === ")") ? p.base : p.align;
        } else if (pending) {
            col = (fu === pending.end) ? pending.col : pending.col + width;
        } else if (fu && SCL_CLOSE[fu]) {
            // find the frame this keyword closes
            var want = SCL_CLOSE[fu];
            col = stmtCol();
            for (var s = stack.length - 1; s >= 0; s--) {
                if (stack[s].kind === want) { col = stack[s].col; break; }
            }
        } else if ((fu === "ELSE" || fu === "ELSIF") && f && (f.kind === "IF" || f.kind === "CASE")) {
            col = f.kind === "CASE" ? f.col + width : f.col;
        } else if (fu === "UNTIL" && f && f.kind === "REPEAT") {
            col = f.col;
        } else if (f && f.kind === "block" && (SCL_SECTION_OPEN[fu] || fu === "STRUCT")) {
            col = f.col + width;
        } else if (f && f.kind === "block" && fu === "BEGIN") {
            col = f.col;
        } else if (f && f.kind === "CASE" && sclIsCaseLabel(toks)) {
            col = f.col + width;
        } else {
            col = stmtCol();
        }

        res.push(col);
        var lineCol = col < 0 ? Math.max(fns, 0) : col;

        // ---- update state from this line's tokens --------------------------
        for (var t = 0; t < toks.length; t++) {
            var tk = toks[t];
            if (tk.t === "s") {
                if (tk.v === "(") {
                    var rest = t + 1 < toks.length;
                    parens.push({
                        align: rest ? lineCol + toks[t + 1].i : stmtColForParen(),
                        base: parens.length ? parens[parens.length - 1].align : (pending ? pending.col : lineCol)
                    });
                } else if (tk.v === ")") {
                    parens.pop();
                }
                continue;
            }
            if (tk.t !== "w") continue;
            var u = tk.u;
            if (pending && u === pending.end) {
                stack.push({ kind: pending.kind, col: pending.col });
                pending = null;
                continue;
            }
            if (SCL_HEADER_END[u] && !pending) {
                if (u === "ELSIF") {
                    pending = { kind: null, end: "THEN", col: lineCol };
                } else {
                    pending = { kind: u, end: SCL_HEADER_END[u], col: lineCol };
                }
                continue;
            }
            if (u === "THEN" && pending === null) continue;
            if (u === "REPEAT" || u === "REGION") {
                stack.push({ kind: u, col: lineCol });
                if (u === "REGION") break;   // the rest of the line is the region name
                continue;
            }
            if (SCL_BLOCK_OPEN[u] && (t === 0)) {
                stack.push({ kind: "block", col: lineCol, body: false });
                continue;
            }
            if (SCL_SECTION_OPEN[u] && t === 0) {
                stack.push({ kind: "section", col: lineCol });
                continue;
            }
            if (u === "STRUCT") {
                stack.push({ kind: "STRUCT", col: lineCol });
                continue;
            }
            if (u === "BEGIN") {
                // close any unterminated sections, enter body
                while (stack.length && stack[stack.length - 1].kind !== "block") stack.pop();
                if (stack.length) stack[stack.length - 1].body = true;
                continue;
            }
            if (u === "UNTIL") continue;   // REPEAT ... UNTIL cond END_REPEAT;
            if (SCL_CLOSE[u]) {
                sclPop(stack, SCL_CLOSE[u]);
                continue;
            }
        }
        // pending header frame with kind null (ELSIF) -> nothing pushed
        if (pending === null) {
            // nothing
        }
        // an ELSIF header completed in this line pushed a {kind:null} frame; drop it
        if (stack.length && stack[stack.length - 1].kind === null) stack.pop();
    }
    return res;

    function stmtColForParen() {
        // '(' was the last token on the line: indent one level from statement
        return (pending ? pending.col : stmtCol()) + width;
    }
}

function sclPop(stack, kind) {
    for (var s = stack.length - 1; s >= 0; s--) {
        if (stack[s].kind === kind) { stack.length = s; return true; }
    }
    return false;
}

// "1..5:", "\"Const\":", "Label, 3:", "ELSE" style CASE selectors
function sclIsCaseLabel(toks) {
    if (!toks.length) return false;
    if (toks[0].t === "w" && (SCL_KEYWORDS[toks[0].u] && toks[0].u !== "TRUE" && toks[0].u !== "FALSE")) return false;
    var depth = 0;
    for (var i = 0; i < toks.length; i++) {
        var v = toks[i].v;
        if (v === "(" || v === "[") depth++;
        else if (v === ")" || v === "]") depth--;
        else if (depth === 0 && (v === ":=" || v === "?=" || v === ";")) return false;
        else if (depth === 0 && v === ":") return true;
    }
    return false;
}

/** Upper-case keywords in one line (strings, comments, symbols untouched). */
function sclUpperLine(line, st) {
    var toks = sclTokenize(line, st);
    var out = line;
    for (var r = 0; r < toks.length; r++) {
        // keep the region name as written
        if (toks[r].t === "w" && toks[r].u === "REGION") { toks.length = r + 1; break; }
    }
    for (var t = toks.length - 1; t >= 0; t--) {
        var tk = toks[t];
        if (tk.t !== "w" || tk.v === tk.u) continue;
        var up = false;
        if (SCL_KEYWORDS[tk.u]) up = true;
        else if (SCL_UPPERCASE_TYPES && SCL_TYPES[tk.u]) up = true;
        else if (SCL_UPPERCASE_FUNCTIONS && SCL_FUNCTIONS[tk.u]) up = true;
        else if (SCL_HEADER_WORDS[tk.u] && t === 0 && toks.length > 1 &&
                 (toks[1].v === ":" || toks[1].v === "=")) up = true;
        else if (/_TO_/.test(tk.u) && SCL_UPPERCASE_FUNCTIONS) up = true;
        if (up) out = out.substring(0, tk.i) + tk.u + out.substring(tk.e);
    }
    return out;
}

/**
 * Format whole text (array of lines): reindent + upper-case keywords.
 * `useTabs`: indent with tabs (width = tab width) instead of spaces.
 */
function sclFormatLines(lines, width, useTabs) {
    var cased = [];
    var st = { comment: null };
    for (var i = 0; i < lines.length; i++) {
        var inComment = st.comment !== null && st.comment !== "{";
        cased.push(inComment ? lines[i] : sclUpperLine(lines[i], st));
    }
    var ind = sclComputeIndents(cased, width);
    var out = [];
    for (var j = 0; j < cased.length; j++) {
        var l = cased[j];
        var body = l.replace(/^[ \t]+/, "").replace(/[ \t]+$/, "");
        if (ind[j] < 0) { out.push(l.replace(/[ \t]+$/, "")); continue; }
        if (body === "") { out.push(""); continue; }
        out.push(sclMakeIndent(ind[j], width, useTabs) + body);
    }
    return out;
}

function sclMakeIndent(cols, width, useTabs) {
    var s = "";
    if (useTabs && width > 0) {
        while (cols >= width) { s += "\t"; cols -= width; }
    }
    while (cols-- > 0) s += " ";
    return s;
}
