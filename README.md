# kate-scl: Siemens SCL in Kate

Support for SCL from TIA Portal and STEP 7 v5.x in Kate (KF6).

*Polska wersja: [README.pl.md](README.pl.md).*

| Part | File | Works in |
|---|---|---|
| Highlighting and code folding | `syntax/scl.xml` | Kate, KWrite, Krusader, KDevelop |
| Indentation while typing | `script/indentation/scl.js` | Kate, KWrite, Krusader |
| Formatting (`Ctrl+Alt+F`) | `script/commands/scl.js` | Kate, KWrite |
| Live syntax checking | `sclplugin` plugin | Kate |
| Command-line checking | `scl-lint` | everywhere |

## Installing on Gentoo (everything at once)

    mkdir -p /var/db/repos/local/kde-misc/kate-scl
    cp gentoo/kde-misc/kate-scl/kate-scl-0.1.ebuild /var/db/repos/local/kde-misc/kate-scl/
    cp kate-scl-0.1.tar.gz /var/cache/distfiles/
    cd /var/db/repos/local/kde-misc/kate-scl && ebuild kate-scl-0.1.ebuild manifest
    emerge -av kde-misc/kate-scl

(Assumes a local repository named `local` in `/etc/portage/repos.conf`.)

## Manual installation (CMake)

    cmake -B build -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    ctest --test-dir build
    sudo cmake --install build

Requires Qt 6; the plugin also needs KF6 TextEditor, I18n, CoreAddons and extra-cmake-modules.
Without KF6: `-DBUILD_KATE_PLUGIN=OFF` (builds only `scl-lint`).

After installing, restart Kate and enable the plugin: **Settings → Configure Kate → Plugins → SCL Checker**.

## Per-user installation without compiling (parts 1 and 2)

    mkdir -p ~/.local/share/org.kde.syntax-highlighting/syntax \
             ~/.local/share/katepart5/script/indentation ~/.local/share/katepart5/script/commands
    cp syntax/scl.xml               ~/.local/share/org.kde.syntax-highlighting/syntax/
    cp script/indentation/scl.js    ~/.local/share/katepart5/script/indentation/
    cp script/commands/scl.js       ~/.local/share/katepart5/script/commands/

(The directory is called `katepart5` in KF6 as well.)

## 1. Highlighting

`*.scl` and `*.udt` files select the **SCL (Siemens)** syntax automatically (manually: Tools →
Highlighting → Sources). Folding covers FUNCTION/FB/OB/DB/TYPE, VAR…END_VAR, STRUCT, IF, CASE,
FOR, WHILE, REPEAT, REGION, CONST, LABEL and comments.

Colors: keywords navy and bold, built-in types dark green and bold, function/block calls
(`LEN(`, `"Fc"(`, `#Instance(`) magenta, parameter names (`IN :=`, `OUT =>`) dark green,
`REGION`/`END_REGION` bold on a background. The colors are hardcoded in `syntax/scl.xml`
(`color=` attributes in `<itemDatas>`), so they don't follow the color theme; with a dark theme,
change them there or in Settings → Configure Kate → Color Themes.

## 2. Indentation and formatting

* After `THEN`, `DO`, `OF`, `BEGIN`, `VAR…`, `STRUCT`, `REGION` the next line is indented;
  `END_…`, `ELSE`, `ELSIF`, `UNTIL` are dedented as soon as they are typed.
* A multi-line IF/WHILE condition gets +1 level, and `THEN`/`DO` on its own line returns to the IF level.
* Call parameters on following lines are aligned to the first parameter after `(`.
* Inside CASE, labels are 1 level deeper and statements 2 levels deeper.
* **Tools → Scripts → SCL → Format SCL** (`Ctrl+Alt+F`): uppercase keywords and re-indent the
  selection or the whole file (a single Undo). Region names, strings, comments, `"symbols"`,
  `#variables` and struct fields are left unchanged. Function names are kept as they are unless
  you enable `SCL_UPPERCASE_FUNCTIONS` in `src/scl-core.js` (then run `./build.sh`).
* Uppercase while typing: after a space, `;`, `(`, `,`, `:`, `=` or Enter, the keyword or type
  before the cursor is converted to uppercase (`if` → `IF`, `int` → `INT`).
  To disable: `SCL_AUTO_UPPERCASE = false` in `src/indent-tail.js`. Convert an existing file with
  the Format SCL command. Highlighting alone can't display `Bool` as `BOOL`, because
  KSyntaxHighlighting doesn't change letter case when rendering, hence the change in the text.
* Built-in types are converted to uppercase as well (`SCL_UPPERCASE_TYPES = true`).
* Indent width and tabs/spaces come from Kate's settings.

## 3. Syntax checking (Kate plugin and `scl-lint`)

Checking runs half a second after each change. Problems are underlined with a squiggle (red for
errors, orange for warnings), get an icon in the margin and a tooltip on hover.
The full list is in the **SCL Problems** panel at the bottom of the window (click to jump to the line).

Errors:
* unmatched / mismatched blocks: `IF` without `END_IF`, `END_FOR` closing an `IF`, `FUNCTION_BLOCK`
  closed by `END_FUNCTION`, missing `END_VAR`, `END_STRUCT`, `END_REGION`, `END_REPEAT`…
* missing `THEN`, `DO`, `OF`, `UNTIL`, `BEGIN`;
* missing `;` (between statements, before `END_IF`/`ELSE`, after `END_IF`/`END_FOR`/…, in declarations);
* unclosed parentheses, strings, `(* *)` comments and `{ }` attributes;
* statements before `BEGIN` or outside a block.

Warnings:
* `#variable` not declared in the block's VAR sections (with a "did you mean …" hint);
* an identifier without `#` (v5 style) that is not declared but is very similar to a declared
  variable (a typo). Global `"…"` symbols are not checked.

From the command line:

    scl-lint file.scl        # file:line:column: error: message

## Tests

    ctest --test-dir build                                   # C++ parser (45 cases)
    node tools/test-kate-glue.js tests/samples/*.scl tests/v5/*.scl
    node tools/sclfmt.js file.scl                            # formatting preview

`tests/samples` are files from TIA Portal; `tests/v5/FB_Motor_v5.scl` is a synthetic v5-style example.

## License

MIT, see [LICENSE](LICENSE).
