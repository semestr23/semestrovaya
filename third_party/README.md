# Сторонние заголовки

Здесь лежат офлайн-копии единственных разрешённых зависимостей:

| Файл | Версия | Лицензия | Где используется |
|---|---|---|---|
| `asio/include/asio.hpp` | 1.30.2 | Boost Software License 1.0 | `server` (сеть, таймеры) |
| `doctest/doctest.h` | 2.4.11 | MIT | `core/tests`, `server/tests` |
| `nlohmann/json.hpp` | 3.11.3 | MIT | `server` (JSON протокола) |

`cmake/Dependencies.cmake` сначала ищет эти файлы и только при их отсутствии
скачивает те же версии через `FetchContent`. Игровое ядро `core` не зависит
ни от одной из них.

Asio подключён как standalone: `ASIO_STANDALONE`, на Windows дополнительно
`_WIN32_WINNT=0x0601` и библиотеки `ws2_32`, `mswsock`.
