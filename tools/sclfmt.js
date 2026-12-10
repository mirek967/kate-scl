#!/usr/bin/env node
// CLI/test runner for the SCL formatter core: node tools/sclfmt.js [-w N] [--tabs] file...
// Prints the formatted file to stdout.
const fs = require("fs"), path = require("path"), vm = require("vm");
const ctx = {}; vm.createContext(ctx);
vm.runInContext(fs.readFileSync(path.join(__dirname, "../src/scl-core.js"), "utf8"), ctx);
let width = 4, tabs = false, files = [];
const a = process.argv.slice(2);
for (let i = 0; i < a.length; i++) {
  if (a[i] === "-w") width = +a[++i];
  else if (a[i] === "--tabs") tabs = true;
  else files.push(a[i]);
}
for (const f of files) {
  const text = fs.readFileSync(f, "utf8").replace(/\r\n/g, "\n");
  const lines = text.split("\n");
  if (lines[lines.length - 1] === "") lines.pop();
  process.stdout.write(ctx.sclFormatLines(lines, width, tabs).join("\n") + "\n");
}
