# kate-scl: Siemens SCL w Kate

*English version: [README.md](README.md).*

Obsługa SCL z TIA Portal i ze STEP 7 v5.x w Kate (KF6).

| Część | Plik | Działa w |
|---|---|---|
| Podświetlanie i zwijanie bloków | `syntax/scl.xml` | Kate, KWrite, Krusader, KDevelop |
| Wcięcia podczas pisania | `script/indentation/scl.js` | Kate, KWrite, Krusader |
| Formatowanie (`Ctrl+Alt+F`) | `script/commands/scl.js` | Kate, KWrite |
| Sprawdzanie składni na żywo | plugin `sclplugin` | Kate |
| Sprawdzanie z wiersza poleceń | `scl-lint` | wszędzie |

## Instalacja na Gentoo (wszystko naraz)

    mkdir -p /var/db/repos/local/kde-misc/kate-scl
    cp gentoo/kde-misc/kate-scl/kate-scl-0.1.ebuild /var/db/repos/local/kde-misc/kate-scl/
    cp kate-scl-0.1.tar.gz /var/cache/distfiles/
    cd /var/db/repos/local/kde-misc/kate-scl && ebuild kate-scl-0.1.ebuild manifest
    emerge -av kde-misc/kate-scl

(Zakłada lokalne repozytorium `local` w `/etc/portage/repos.conf`.)

## Instalacja ręczna (CMake)

    cmake -B build -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    ctest --test-dir build
    sudo cmake --install build

Wymaga Qt 6, a dla pluginu także KF6 TextEditor, I18n, CoreAddons i extra-cmake-modules.
Bez KF6: `-DBUILD_KATE_PLUGIN=OFF` (zbuduje tylko `scl-lint`).

Po instalacji zrestartuj Kate i włącz plugin: **Ustawienia → Konfiguruj Kate → Wtyczki → SCL Checker**.

## Instalacja tylko dla użytkownika, bez kompilacji (części 1 i 2)

    mkdir -p ~/.local/share/org.kde.syntax-highlighting/syntax \
             ~/.local/share/katepart5/script/indentation ~/.local/share/katepart5/script/commands
    cp syntax/scl.xml               ~/.local/share/org.kde.syntax-highlighting/syntax/
    cp script/indentation/scl.js    ~/.local/share/katepart5/script/indentation/
    cp script/commands/scl.js       ~/.local/share/katepart5/script/commands/

(Katalog nazywa się `katepart5` także w KF6.)

## 1. Podświetlanie

Pliki `*.scl` i `*.udt` wybierają składnię **SCL (Siemens)** automatycznie (ręcznie: Narzędzia →
Tryb podświetlania → Sources). Zwijane są: FUNCTION/FB/OB/DB/TYPE, VAR…END_VAR, STRUCT, IF, CASE,
FOR, WHILE, REPEAT, REGION, CONST, LABEL i komentarze.

Kolory: słowa kluczowe granatowe i pogrubione, typy wbudowane ciemnozielone i pogrubione,
wywołania funkcji/bloków (`LEN(`, `"Fc"(`, `#Instancja(`) magenta, nazwy parametrów (`IN :=`,
`OUT =>`) ciemnozielone, `REGION`/`END_REGION` pogrubione na tle. Kolory są wpisane na sztywno
w `syntax/scl.xml` (atrybuty `color=` w `<itemDatas>`), więc nie zmieniają się z motywem; przy
ciemnym motywie zmień je tam albo w Ustawienia → Kolory → Style podświetlania tekstu.

## 2. Wcięcia i formatowanie

* Po `THEN`, `DO`, `OF`, `BEGIN`, `VAR…`, `STRUCT`, `REGION` następna linia jest wcięta;
  `END_…`, `ELSE`, `ELSIF`, `UNTIL` cofają się od razu po wpisaniu.
* Wieloliniowy warunek IF/WHILE dostaje +1 poziom, a `THEN`/`DO` w osobnej linii wraca do poziomu IF.
* Parametry wywołania w kolejnych liniach są wyrównane do pierwszego parametru po `(`.
* W CASE etykiety są o 1 poziom, a instrukcje o 2 poziomy głębiej.
* **Narzędzia → Skrypty → SCL → Format SCL** (`Ctrl+Alt+F`): słowa kluczowe wielkimi literami
  i ponowne wcięcie zaznaczenia albo całego pliku (jedno „Cofnij”). Nazwy regionów, łańcuchy,
  komentarze, `"symbole"`, `#zmienne` i pola struktur zostają bez zmian. Nazwy funkcji zostają,
  jak są, chyba że włączysz `SCL_UPPERCASE_FUNCTIONS` w `src/scl-core.js` (potem `./build.sh`).
* Wielkie litery podczas pisania: po wpisaniu spacji, `;`, `(`, `,`, `:`, `=` albo Enter
  słowo kluczowe lub typ przed kursorem zamienia się na wielkie litery (`if` → `IF`, `int` → `INT`).
  Wyłączenie: `SCL_AUTO_UPPERCASE = false` w `src/indent-tail.js`. Istniejący plik zamienisz
  poleceniem Format SCL. Podświetlanie samo nie umie pokazać `Bool` jako `BOOL`, bo KSyntaxHighlighting
  nie zmienia wielkości liter przy wyświetlaniu, stąd zmiana w tekście.
* Typy wbudowane też zamieniane są na wielkie litery (`SCL_UPPERCASE_TYPES = true`).
* Szerokość wcięcia i taby/spacje biorą się z ustawień Kate.

## 3. Sprawdzanie składni (plugin Kate i `scl-lint`)

Sprawdzanie odbywa się pół sekundy po każdej zmianie. Błędy są podkreślone falką (czerwoną dla
błędów, pomarańczową dla ostrzeżeń), mają ikonę na marginesie i dymek po najechaniu myszą.
Pełna lista jest w panelu **SCL Problems** na dole okna (kliknięcie przenosi do linii).

Błędy:
* niesparowane / pomylone bloki: `IF` bez `END_IF`, `END_FOR` zamykające `IF`, `FUNCTION_BLOCK`
  zamknięte `END_FUNCTION`, brak `END_VAR`, `END_STRUCT`, `END_REGION`, `END_REPEAT`…
* brak `THEN`, `DO`, `OF`, `UNTIL`, `BEGIN`;
* brak `;` (między instrukcjami, przed `END_IF`/`ELSE`, po `END_IF`/`END_FOR`/…, w deklaracjach);
* niezamknięte nawiasy, łańcuchy, komentarze `(* *)` i atrybuty `{ }`;
* instrukcje przed `BEGIN` albo poza blokiem.

Ostrzeżenia:
* `#zmienna` niezadeklarowana w sekcjach VAR bloku (z podpowiedzią „did you mean …”);
* identyfikator bez `#` (styl v5), który nie jest zadeklarowany, ale jest bardzo podobny do
  zadeklarowanej zmiennej (literówka). Symbole globalne `"…"` nie są sprawdzane.

Z wiersza poleceń:

    scl-lint plik.scl        # plik:linia:kolumna: error: komunikat

## Testy

    ctest --test-dir build                                   # parser C++ (45 przypadków)
    node tools/test-kate-glue.js tests/samples/*.scl tests/v5/*.scl
    node tools/sclfmt.js plik.scl                            # podgląd formatowania

`tests/samples` to pliki z TIA Portal; `tests/v5/FB_Motor_v5.scl` to syntetyczny przykład w stylu v5.
