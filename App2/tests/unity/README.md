# tests/unity/

[Unity](https://github.com/ThrowTheSwitch/Unity) — test-framework for C.
Vendoret **v2.6.1** (MIT, se `LICENSE.txt`): `unity.c`, `unity.h`, `unity_internals.h`.

Kompileres som statisk bibliotek af `SW_U3_REBUILD/CMakeLists.txt` og linkes ind i
hvert testmål via `add_unity_test()`. Opdatér ved at hente samme tre filer fra et
nyt release-tag — rør dem ellers ikke (behandl som ekstern afhængighed).
