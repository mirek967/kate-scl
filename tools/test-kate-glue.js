// Simulate Kate: load built scripts with mock document/view and run them.
const fs = require("fs"), vm = require("vm");
function load(file, lines) {
  const ctx = {
    i18n: s => s, debug: () => {},
    require: () => {},
    Range: function (a, b, c, d) { this.start = { line: a, column: b }; this.end = { line: c, column: d }; },
  };
  const doc = { L: lines.slice(), line(i) { return this.L[i]; }, lines() { return this.L.length; },
    lineLength(i) { return this.L[i].length; }, editBegin() {}, editEnd() {}, variable() { return ""; },
    removeText(r, c, l2, c2) { if (typeof r === "number") r = { start: { line: r, column: c }, end: { line: l2, column: c2 } };
      const l = this.L[r.start.line]; this.L[r.start.line] = l.slice(0, r.start.column) + l.slice(r.end.column); },
    insertText(l, c, t) { const s = this.L[l]; this.L[l] = s.slice(0, c) + t + s.slice(c); } };
  ctx.document = doc;
  ctx.view = { hasSelection: () => false, cursorPosition: () => ({ line: 0, column: 0 }), setCursorPosition() {},
    align(r) { // emulate Kate "Format Indentation": call indent() line by line, apply result
      for (let l = r.start.line; l <= r.end.line; l++) {
        const res = ctx.indent(l, 4, "");
        if (typeof res === "number" && res >= 0) doc.L[l] = " ".repeat(res) + doc.L[l].replace(/^\s+/, "");
      } } };
  vm.createContext(ctx);
  vm.runInContext(fs.readFileSync("script/indentation/scl.js", "utf8"), ctx);
  const ind = ctx.indent;
  vm.runInContext(fs.readFileSync(file, "utf8"), ctx);
  ctx.indent = ind;
  return ctx;
}
let fails = 0;
for (const f of process.argv.slice(2)) {
  const lines = fs.readFileSync(f, "utf8").replace(/\r\n/g, "\n").replace(/\n$/, "").split("\n");
  const ctx = load("script/commands/scl.js", lines);
  ctx.sclFormat();
  const viaKate = ctx.document.L.map(l => l.replace(/\s+$/, "")).join("\n");
  const coreCtx = {}; vm.createContext(coreCtx);
  vm.runInContext(fs.readFileSync("src/scl-core.js", "utf8"), coreCtx);
  const viaCore = coreCtx.sclFormatLines(lines, 4, false).join("\n");
  const ok = viaKate === viaCore; if (!ok) fails++;
  console.log((ok ? "OK   " : "DIFF ") + f);
  // trigger-char behaviour
  if (ctx.indent.length !== 3) { console.log("indent() signature wrong"); fails++; }
}
// typing test: "END_IF" typed on an over-indented line gets pulled back
{
  const ctx = load("script/commands/scl.js", ["FUNCTION f : VOID", "BEGIN", "    IF a THEN", "        b := 1;", "        END_IF"]);
  const r = ctx.indent(4, 4, "F"); console.log("END_IF trigger ->", r, r === 4 ? "OK" : "FAIL"); if (r !== 4) fails++;
  const r2 = ctx.indent(3, 4, "e"); console.log("non-keyword trigger ->", r2, r2 === -2 ? "OK" : "FAIL"); if (r2 !== -2) fails++;
}
// auto upper-case while typing
function typed(lines, cur, ch) {
  const ctx = load("script/commands/scl.js", lines);
  ctx.view.cursorPosition = () => ({ line: cur[0], column: cur[1] });
  ctx.indent(cur[0], 4, ch);
  return ctx.document.L;
}
const cases = [
  [["FUNCTION f : VOID", "VAR_TEMP", "  x : int;"], [2, 10], ";", "  x : INT;"],
  [["FUNCTION f : VOID", "BEGIN", "  if "], [2, 5], " ", "  IF "],
  [["FUNCTION f : VOID", "BEGIN", "  #a := 'if and ' "], [2, 18], " ", "  #a := 'if and ' "],
  [["FUNCTION f : VOID", "BEGIN", "  // if not "], [2, 12], " ", "  // if not "],
  [["FUNCTION f : VOID", "BEGIN", "  region if then "], [2, 17], " ", "  REGION if then "],
  [["FUNCTION f : VOID", "BEGIN", "  #b := not #if_x and "], [2, 22], " ", "  #b := NOT #if_x AND "],
  [["FUNCTION f : VOID", "BEGIN", "  (* if", "  if "], [3, 5], " ", "  if "],
];
for (const [lines, cur, ch, want] of cases) {
  const got = typed(lines, cur, ch)[cur[0]];
  const ok = got === want; if (!ok) fails++;
  console.log((ok ? "OK   " : "FAIL ") + JSON.stringify(lines[cur[0]]) + " -> " + JSON.stringify(got));
}
{ // Enter after "end_if;"
  const L = typed(["FUNCTION f : VOID", "BEGIN", "  if a then", "  end_if;", ""], [4, 0], "\n");
  const ok = L[3] === "  END_IF;" && L[2] === "  if a then"; if (!ok) fails++;
  console.log((ok ? "OK   " : "FAIL ") + "newline upper-cases previous line: " + JSON.stringify(L[3]));
}
process.exit(fails ? 1 : 0);
