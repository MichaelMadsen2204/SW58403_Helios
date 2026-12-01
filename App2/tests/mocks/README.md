# App2/tests/mocks/

Én mock pr. driver: `mock_<drivernavn>.c/.h`. Mocken implementerer samme interface som den
rigtige driver plus kontrolfunktioner til testene (set-return, get-last-arg, call-count, reset),
jf. CONVENTIONS.md §11 "Mock-krav".

## Driver-seam (mønstret)

Seamen er link-tid, ikke `#ifdef`:

- Produktionskoden kender kun driverens header (`src/drv/drv_<x>.h`). Headeren må ikke
  inkludere Harmony.
- På target linkes `src/drv/drv_<x>.c` (som bruger Harmony/PLIB).
- På host linkes `tests/mocks/mock_drv_<x>.c` i stedet. Det vælges pr. testmål i
  `add_unity_test(...)` i `App2/CMakeLists.txt`.

Eksemplet i repoet er tidskilden: `src/drv/drv_time.h` → `mock_drv_time.c`
(`MockDrvTime_Reset/SetMs/AdvanceMs/GetCallCount`), brugt i `tests/test_mock_drv_time.c`, som
også viser en eksempel-forbruger med timeout over wrap.

Kontrolfunktioner hedder `MockDrv<Modul>_<Handling>` og nulstilles i testens `setUp()`.

En `#ifdef UNIT_TEST`-seam inde i et target-modul (host-test-seam) er en anden ting. Modellerer
den genereret kodes adfærd, gælder CONVENTIONS §11 "Host-seam der modellerer genereret kode".
