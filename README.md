# Risk-lite: сетевая пошаговая стратегия с одновременными приказами

Семестровый проект. Игровое ядро — C++17, сервер — однопоточный TCP на standalone Asio,
клиент — консольный Python 3.10+ (только стандартная библиотека).

## Состояние по этапам

| Этап | Содержание | Статус |
|---|---|---|
| 1 | Скелет: CMake, зависимости, структура каталогов, документация | готово |
| 2 | `core`: типы, карта, валидатор приказов, `resolve()`, тесты | готово |
| 3 | `server`: фрейминг, `Connection`, HELLO/WELCOME, PING, логи | готово |
| 4 | Лобби и комнаты: LIST/CREATE/JOIN/LEAVE/SET_READY/START_GAME | готово |
| 5 | Игровой цикл: GAME_STARTED, SUBMIT_ORDERS, READY_STATE, таймер, RESOLUTION, GAME_OVER | готово |
| 6 | Чат, `CONNECTION`, `RESUME`, лимиты и rate limit | готово |
| 7 | Python-клиент: окно на tkinter, сеть, лобби, карта, приказы, реконнект | готово |
| 8 | Боты, нагрузочный тест, финальные документы | готово |

## Структура

```text
core/          игровая модель C++ (без сети и ввода-вывода)
  include/risk/  публичные заголовки
  src/           реализация
  tests/         doctest-тесты
server/        TCP-сервер на standalone Asio
  include/server/  фрейминг, Connection, Server, сессии, лог
  tests/           doctest-тесты фрейминга
client-python/ консольный клиент и боты
docs/          PROTOCOL.md, DECISIONS.md
scripts/       запуск сервера, двух клиентов и нагрузочный тест
tests/         интеграционные проверки протокола
third_party/   офлайн-копии asio, doctest.h и json.hpp
cmake/         подключение зависимостей
```

## Сборка

Зависимости: CMake 3.16+, компилятор C++17 (MSVC 2019+, g++ 10+, clang 12+).

```bash
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Windows / MSVC:

```bat
cmake -S . -B build -G "Visual Studio 16 2019" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Linux / g++:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

### Зависимости офлайн

`third_party/asio/include`, `third_party/doctest/doctest.h` и `third_party/nlohmann/json.hpp`
уже лежат в проекте, `cmake/Dependencies.cmake` подхватывает их автоматически — сеть при
сборке не нужна. Если файлов нет, CMake скачает те же версии через `FetchContent`
(Asio 1.30.2, doctest v2.4.11, nlohmann/json v3.11.3). Положить вручную:

```text
third_party/asio/include/asio.hpp
third_party/doctest/doctest.h
third_party/nlohmann/json.hpp
```

## Запуск сервера

```bash
./build/server/risk_server --port 5555 --log server.log
```

Windows: `build\server\risk_server.exe --port 5555`. Сервер пишет лог в консоль и в файл,
в строках есть префиксы `[room] [playerId]`. Ctrl+C закрывает акцептор и дожидается
отправки очередей.

На этапе 4 сервер умеет: список комнат, создание (id — 6 символов base32), вход/выход,
готовность, старт хостом, передачу хоста при выходе, автоматическое удаление пустой
комнаты. Лимиты: 50 комнат, 4 игрока в комнате, 200 соединений.

На этапе 5 `START_GAME` рассылает личный `GAME_STARTED`, `PHASE_CHANGE` с дедлайном
`ORDERS` и пустой `READY_STATE`. Приказы валидируются ядром и сервером, отсутствующие
к дедлайну считаются `HOLD`, при готовности всех раунд разрешается сразу. `RESOLUTION`
содержит события боя и `INCOME` следующего раунда; на 20-м раунде или при перевесе
приходит `GAME_OVER`. Комната после финала остаётся в фазе `FINISHED`.

На этапе 6 добавлены чат (`global` и личный), `CONNECTION`, `RESUME` с сохранением
сессии на 120 секунд и возвратом через `SNAPSHOT`, удаление комнаты через 300 секунд
после того, как все игроки отключились, и rate limit (burst 30, пополнение 20 сообщений
в секунду). В лобби место освобождается после истечения 120 с; в идущей игре место
и `playerId` сохраняются, недостающие приказы считаются `HOLD`. Для тестов таймауты
можно уменьшить: `--session-grace N --room-idle N` (по умолчанию 120 и 300).

Проверка протокола без клиента:

```bash
python tests/integration/smoke_stage3.py --server build/server/risk_server
python tests/integration/check_stage3.py
python tests/integration/check_stage4.py
python tests/integration/check_stage5.py
python tests/integration/check_stage6.py
python tests/integration/check_stage7.py
python tests/integration/check_gui.py
```

Все проверки — Python, без PowerShell. `proto.py` содержит общие помощники: сырые
кадры, ожидание сообщений, запуск и остановка сервера. `smoke_stage3.py` и
`check_stage3.py` проверяют рукопожатие и ошибки транспорта, `check_stage4.py` —
сценарий лобби на четырёх клиентах, `check_stage5.py` — полный игровой цикл с
таймером и финалом, `check_stage6.py` — чат, rate limit, `RESUME` с черновиком
приказов, истечение сессии и удаление простаивающей комнаты, `check_stage7.py` —
клиентский API на живом сервере и запуск `main.py --console`, `check_gui.py` —
оконный клиент: подключение, комната, старт партии и приказы.


## Клиент

Python 3.10+ с tkinter (официальная сборка с python.org), больше ничего не нужно:
сеть, интерфейс и боты — на стандартной библиотеке.

```bash
cd client-python
python main.py --host 127.0.0.1 --port 5555 --nick Анна
```

Открывается окно игры:

- **Лобби** — список комнат, кнопки `Обновить` и `Войти`, форма `Создать`
  (название, 2–4 игрока, 30–300 секунд на приказы).
- **Комната** — список игроков с готовностью, кнопки `Готов`, `Начать игру`
  (только хост) и `Выйти`.
- **Партия** — доска 4×4: клик по своей территории, затем по цели, режимы
  `Атака` (сила от 1 до гарнизона), `Поддержка`, `Держать`; справа черновик приказов
  с кнопками `Отправить приказы`, `Убрать`, `Очистить`, `В лобби`; ниже журнал
  раундов и чат (общий или личный).

Консольный режим остался для отладки и автотестов: тот же флаг `--console`.

```bash
python main.py --console --host 127.0.0.1 --port 5555 --nick Анна
```

### Клиент в виде .exe

Сборка одного файла через PyInstaller (нужен `pip install pyinstaller`, ставится скриптом
автоматически):

```bat
scripts\build_client_exe.bat
```

Результат — `dist\RiskLiteClient.exe` (~12 МБ): Python и tkinter внутри, на другом компьютере
устанавливать Python не нужно. Параметры те же, что у `main.py`:

```bat
dist\RiskLiteClient.exe --host 192.168.0.10 --port 5555 --nick Анна
```

Без аргументов клиент подключается к `127.0.0.1:5555`. Окно без консоли, поэтому `--console`
в exe не используется — для консольного режима запускайте `main.py`. Сборка кладёт рабочие
файлы в `build\pyinstaller`, готовый exe — в `dist\`.

Лобби: `rooms`, `create <имя> <2..4> [сек]`, `join <id>`, `ready [on|off]`,
`start`, `leave`, `status`.
Игра: `A <от> <куда> <сила>`, `S <от> <куда>`, `H <территория>`, `done`,
`clear`, `map`, `status`.
Общее: `chat <текст>`, `pm <playerId> <текст>`, `help`, `quit`.

Карта в консоли — сетка 4x4, клетка `[07:a=5]`: id, буква владельца (A–D, `-` нейтраль),
армия; свои территории выделены жирным. Цвета отключаются, если вывод не в терминал
или задан `NO_COLOR`. В обоих режимах клиент сам переподключается: до 10 попыток
`RESUME`, место в идущей игре сохраняется.


## Сценарий демонстрации

1. Соберите проект: `cmake -S . -B build && cmake --build build`.
2. Запустите сервер: `scripts\run_server.bat` (Windows) или `./scripts/run_server.sh`.
3. Откройте два окна клиента: `scripts\run_clients.bat` или `./scripts/run_clients.sh`,
   либо вручную — `python client-python/main.py --nick Анна` и `--nick Борис`.
4. В окне Анны: `Создать` (название `demo`, 2 игрока, 60 секунд) — id комнаты
   появится в заголовке. Во втором окне: `Обновить`, выбрать комнату, `Войти`.
5. Оба нажимают `Готов`, затем хост — `Начать игру`.
6. Приказы: клик по территории 5, затем по территории 1, сила 4, `Отправить приказы`.
   Второму достаточно отправить пустой список. После ответа сервера доска и журнал
   обновятся.
7. Чат: поле внизу, «Общий чат» или «Личное» плюс получатель.
8. После финала — `В лобби`, чтобы вернуться к списку комнат.

Реконнект проверяется скриптами `check_stage6.ps1` и `check_stage7.py`: клиент сам
пробует `RESUME` и получает `SNAPSHOT` с черновиком.

## Нагрузочный тест

```bash
python scripts/load_test.py --bots 8 --rooms 2 --duration 8
```

Скрипт поднимает сервер, запускает 8 ботов в двух комнатах, ждёт `GAME_OVER` и проверяет,
что в логе есть разрешения раундов и ни одного `ERROR`. Ожидаемая строка:

```text
BOTS_SUMMARY bots=8 rooms=2 games_over=8 rounds=160 orders=387 errors=0
```

Ботов можно запустить отдельно:
`python client-python/bots/bot_client.py --bots 8 --rooms 2 --duration 10`.

## Скрипты

| Файл | Назначение |
|---|---|
| `scripts/run_server.bat` / `.sh` | сервер на порту 5555 (`PORT` для sh) |
| `scripts/run_clients.bat` / `.sh` | два окна клиента, Anna и Boris |
| `scripts/load_test.py` | нагрузка 8 ботов / 2 комнаты, обёртки `.bat`/`.sh` |

## Возможные расширения

- **Фаза ручного распределения подкреплений.** Добавить `REINFORCE{round, placements:[{to,count}]}`
  и фазу `REINFORCE` между `ORDERS` и `RESOLUTION`; бюджет подкреплений — число территорий,
  лимит армии тот же (20). Требует правки FSM комнаты и протокола (через `docs/DECISIONS.md`).
- **Карты разного размера** — вынести граф в конфигурационный файл, `kTerritoryCount` сделать
  параметром состояния.
- **Туман войны** — отдавать клиенту только армии на смежных территориях.
- **Наблюдатели (spectators)** — отдельный флаг сессии, получают `SNAPSHOT` и `RESOLUTION` без права приказов.
- **Реплеи** — сохранять `RESOLUTION`-события в JSONL и проигрывать обратно.
- **История чата** — буфер на 100 сообщений в комнате.
- **TLS и авторизация** — только как отдельный слой поверх транспорта, ядро не затрагивается.

## Лицензии зависимостей

doctest — MIT, nlohmann/json — MIT. Обе используются только в тестах и сетевом слое,
`core` от них не зависит.
