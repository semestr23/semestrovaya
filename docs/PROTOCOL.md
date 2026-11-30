# Протокол Risk-lite

Версия протокола: **1**. Документ описывает транспорт, фрейминг, карту, все сообщения
лобби и игрового цикла, а также примеры реального лога.

## Транспорт и фрейминг

- TCP, один `asio::io_context`, все операции асинхронные.
- Фрейм: 4 байта длины payload в big-endian (`struct.pack(">I")`), затем payload.
- Payload — UTF-8 JSON-объект с обязательными полями `"t"` (тип) и `"id"` (uint32;
  `0` для broadcast-сообщений сервера).
- Максимум 64 КиБ на фрейм, иначе `ERROR FRAME_TOO_LARGE` и закрытие соединения.
- Невалидный JSON → `ERROR BAD_JSON`, соединение остаётся открытым.
- Неизвестный `t` → `ERROR UNKNOWN_TYPE`, соединение остаётся открытым.
- Первое сообщение — `HELLO`; если его нет за 5 секунд, соединение закрывается.

## Карта

16 территорий, id = `row * 4 + col`:

```text
 0  1  2  3
 4  5  6  7
 8  9 10 11
12 13 14 15
```

Рёбра: горизонтальные и вертикальные связи сетки, плюс диагонали `0–5`, `3–6`,
`8–13`, `11–14`. Всего 28 рёбер, степени 2..5, граф связный.

| id | координата | соседи |
|---:|---|---|
| 0 | r0c0 | 1, 4, 5 |
| 1 | r0c1 | 0, 2, 5 |
| 2 | r0c2 | 1, 3, 6 |
| 3 | r0c3 | 2, 6, 7 |
| 4 | r1c0 | 0, 5, 8 |
| 5 | r1c1 | 0, 1, 4, 6, 9 |
| 6 | r1c2 | 2, 3, 5, 7, 10 |
| 7 | r1c3 | 3, 6, 11 |
| 8 | r2c0 | 4, 9, 12, 13 |
| 9 | r2c1 | 5, 8, 10, 13 |
| 10 | r2c2 | 6, 9, 11, 14 |
| 11 | r2c3 | 7, 10, 14, 15 |
| 12 | r3c0 | 8, 13 |
| 13 | r3c1 | 8, 9, 12, 14 |
| 14 | r3c2 | 10, 11, 13, 15 |
| 15 | r3c3 | 11, 14 |

Стартовая раздача (Д-2 в `DECISIONS.md`): список
`0, 5, 10, 3, 12, 7, 15, 4, 11, 8, 2, 13`; игрок `p` получает три подряд идущих
элемента начиная с `3p`. Остальные территории нейтральные, гарнизон 2.

## Сообщения этапа 3

### Клиент → сервер

| t | поля | смысл |
|---|---|---|
| `HELLO` | `protocol:int`, `nickname:str` | рукопожатие, `protocol = 1` |
| `PING` | `ts:int` | проверка связи |

`nickname` обрезается от пробелов по краям, допустимая длина 1..32 байта UTF-8.
`HELLO` обязан быть первым сообщением; иначе `ERROR BAD_PROTOCOL`, а через 5 секунд
без рукопожатия соединение закрывается.

### Сервер → клиент

| t | поля | смысл |
|---|---|---|
| `WELCOME` | `sessionId:str`, `playerId:int`, `protocol:int` | успешное подключение |
| `PONG` | `ts:int` | ответ на пинг |
| `ERROR` | `code:str`, `msg:str`, `id?:int` | ошибка, `id` повторяет `id` запроса |

`sessionId` — 32 шестнадцатеричных символа. `playerId` — глобальный номер сессии,
он же используется в комнатах и в `SNAPSHOT` (см. Д-12 в `DECISIONS.md`).
`id` ответа всегда равен `id` запроса; у `FRAME_TOO_LARGE` и broadcast-сообщений — `0`.

Реализованные коды `ERROR`: `BAD_JSON`, `BAD_PROTOCOL`, `UNKNOWN_TYPE`, `FRAME_TOO_LARGE`.
Остальные коды из ТЗ появятся на этапах 4–6.

### Пример обмена

```text
C: {"t":"HELLO","id":1,"protocol":1,"nickname":"анна"}
S: {"t":"WELCOME","id":1,"sessionId":"6f1c0a9d4b2e47f8a3c5d6e7f8091a2b","playerId":0,"protocol":1}
C: {"t":"PING","id":2,"ts":1730000000}
S: {"t":"PONG","id":2,"ts":1730000000}
C: {"t":"PING","id":3,"ts":1}
C: (payload не JSON)
S: {"t":"ERROR","id":0,"code":"BAD_JSON","msg":"payload is not valid JSON"}
C: {"t":"NOPE","id":4}
S: {"t":"ERROR","id":4,"code":"UNKNOWN_TYPE","msg":"unknown message type: NOPE"}
```

Кадр `FRAME_TOO_LARGE` выглядит так: сервер получает 4 байта длины больше 65536,
отвечает `{"t":"ERROR","id":0,"code":"FRAME_TOO_LARGE","msg":"frame exceeds 64 KiB"}`
и закрывает соединение.

## Сообщения этапа 4 (лобби)

### Клиент → сервер

| t | поля | смысл |
|---|---|---|
| `LIST_ROOMS` | — | запрос списка комнат |
| `CREATE_ROOM` | `name:str`, `maxPlayers:int`, `orderTimeoutSec:int` | создать комнату |
| `JOIN_ROOM` | `roomId:str` | войти в комнату |
| `LEAVE_ROOM` | — | выйти из комнаты |
| `SET_READY` | `ready:bool` | готовность в лобби |
| `START_GAME` | — | старт (только хост) |

Ограничения: `name` после обрезки пробелов — 1..32 байта UTF-8; `maxPlayers` — 2..4;
`orderTimeoutSec` по умолчанию 90 и зажимается в 30..300; не больше 50 комнат;
создавать и входить можно только не находясь в другой комнате.

### Сервер → клиент

| t | поля | смысл |
|---|---|---|
| `ROOM_LIST` | `rooms:[{id,name,players,maxPlayers,phase,hostId}]` | список комнат, отсортирован по `id` |
| `ROOM_UPDATE` | `room:{id,name,hostId,phase,players:[{id,nickname,ready,connected}]}` | состояние лобби |

`ROOM_UPDATE` уходит всем участникам комнаты как broadcast с `id = 0`, в том числе
инициатору действия. `id` в `players[]` — глобальный `playerId` из `WELCOME`.
Фазы комнаты на текущем этапе: `LOBBY` и `STARTING` (промежуточная после `START_GAME`,
на этапе 5 её сменят `GAME_STARTED` и фазы `ORDERS`/`RESOLUTION`).

`LEAVE_ROOM` не имеет личного ответа: после успешного выхода клиент сам запрашивает
`LIST_ROOMS`. Остальные участники получают `ROOM_UPDATE`; пустая комната удаляется.
В фазе `ORDERS` выход запрещён (`WRONG_PHASE`), после `GAME_OVER` — разрешён.

### Пример обмена

```text
A: {"t":"CREATE_ROOM","id":2,"name":"Комната 1","maxPlayers":2,"orderTimeoutSec":90}
A: {"t":"ROOM_UPDATE","id":0,"room":{"id":"K7M2QA","name":"Комната 1","hostId":0,
    "phase":"LOBBY","players":[{"id":0,"nickname":"анна","ready":false,"connected":true}]}}
B: {"t":"LIST_ROOMS","id":2}
B: {"t":"ROOM_LIST","id":2,"rooms":[{"id":"K7M2QA","name":"Комната 1","players":1,
    "maxPlayers":2,"phase":"LOBBY","hostId":0}]}
B: {"t":"JOIN_ROOM","id":3,"roomId":"K7M2QA"}
A,B: {"t":"ROOM_UPDATE","id":0,"room":{...,"players":[...]}}
B: {"t":"START_GAME","id":4}
B: {"t":"ERROR","id":4,"code":"NOT_HOST","msg":"only the host can do that"}
A: {"t":"START_GAME","id":5}
A: {"t":"ERROR","id":5,"code":"WRONG_PHASE","msg":"action is not allowed in the current phase"}
```

Коды этапа 4: `ROOM_NOT_FOUND`, `ROOM_FULL`, `NOT_HOST`, `GAME_ALREADY_STARTED`,
`WRONG_PHASE`, `NOT_IN_ROOM`, `BAD_PROTOCOL` (некорректные поля, попытка создать или
войти, уже находясь в комнате), `RATE_LIMITED` (достигнут лимит 50 комнат).

## Сообщения этапа 5 (игровой цикл)

### Клиент → сервер

| t | поля | смысл |
|---|---|---|
| `SUBMIT_ORDERS` | `round:int`, `orders:[Order]` | сдать или перезаписать приказы до дедлайна |

`Order`:

```json
{"from": 5, "type": "ATTACK", "to": 1, "force": 4}
{"from": 5, "type": "SUPPORT", "to": 1}
{"from": 5, "type": "HOLD"}
```

`ATTACK`: `1 <= force <= army[from]`, `to` смежна с `from`. `SUPPORT`: `to` смежна,
даёт +1 стороне владельца `from` в битве за `to`. `HOLD` — отсутствие действия,
поля `to`/`force` игнорируются. На одну территорию — не больше одного приказа.
`round` обязан совпадать с текущим, иначе `ERROR STALE_ROUND`. Проверки:
`NOT_YOUR_TERRITORY`, `NOT_ADJACENT`, `INVALID_ORDER`, `WRONG_PHASE`.

### Сервер → клиент

| t | поля | смысл |
|---|---|---|
| `GAME_STARTED` | `playerId:int`, `state:State` | личный старт партии |
| `PHASE_CHANGE` | `phase:"ORDERS"`, `round:int`, `deadlineMs:int` | начало раунда и дедлайн |
| `READY_STATE` | `mask:[int]`, `total:int` | кто сдал приказы (без содержимого) |
| `RESOLUTION` | `round:int`, `events:[Event]` | итоги раунда |
| `GAME_OVER` | `winner:int\|null`, `reason:str`, `scores:[{playerId,territories,armies}]` | конец партии |

`State`:

```json
{"round": 3, "phase": "ORDERS",
 "territories": [{"id": 0, "owner": 0, "army": 5}, {"id": 1, "owner": -1, "army": 2}],
 "players": [{"id": 0, "nickname": "анна", "connected": true, "eliminated": false, "alive": true}]}
```

`owner` и `players[].id` — глобальные `playerId` из `WELCOME` (Д-12), нейтраль — `-1`.
`deadlineMs` — абсолютное время Unix в миллисекундах. `READY_STATE.mask` — `playerId`
сдавших, `total` — число мест в партии. Маска не раскрывает содержимое приказов
и не содержит номеров территорий.

`Event` (поле `type` — одно из значений):

| type | поля |
|---|---|
| `ATTACK` | `from`, `to`, `force`, `owner` |
| `SUPPORT` | `from`, `to`, `owner` |
| `SUPPORT_CUT` | `from`, `to` |
| `CAPTURED` | `territory`, `owner`, `army` |
| `REPELLED` | `territory`, `owner`, `army` |
| `DEVASTATED` | `territory` |
| `INCOME` | `owner`, `territory`, `army` |
| `ELIMINATED` | `playerId` |

### Порядок раунда

1. `GAME_STARTED` каждому игроку, затем `PHASE_CHANGE{ORDERS, round:1}`
   и `READY_STATE{mask:[], total:N}`.
2. Игроки шлют `SUBMIT_ORDERS`; после каждого приёма всем уходит `READY_STATE`.
3. Когда сдали все (или истёк `deadlineMs`), сервер разрешает раунд и рассылает
   `RESOLUTION`. Приказы отсутствующих считаются `HOLD`.
4. Если партия не закончена — `PHASE_CHANGE` следующего раунда, пустой `READY_STATE`,
   новый таймер. Иначе — `GAME_OVER`.

`RESOLUTION` раунда `N` содержит события боя и `INCOME` **следующего** раунда `N+1`.
Раунд 1 начинается без дохода (Д-24). `GAME_OVER` отдельным сообщением, а не событием
внутри `RESOLUTION` (Д-28); причины: `territories`, `last_player`, `round_limit`.

### Пример обмена

```text
A: {"t":"SUBMIT_ORDERS","id":10,"round":1,"orders":[]}
A,B: {"t":"READY_STATE","id":0,"mask":[0],"total":2}
B: {"t":"SUBMIT_ORDERS","id":5,"round":1,"orders":[]}
A,B: {"t":"READY_STATE","id":0,"mask":[0,1],"total":2}
A,B: {"t":"RESOLUTION","id":0,"round":1,"events":[
      {"type":"INCOME","owner":0,"territory":0,"army":4}, ...]}
A,B: {"t":"PHASE_CHANGE","id":0,"phase":"ORDERS","round":2,"deadlineMs":1764300000000}
A,B: {"t":"READY_STATE","id":0,"mask":[],"total":2}
```

При дедлайне сервер сам рассылает `RESOLUTION` и следующий `PHASE_CHANGE`; в лог
пишется `orders deadline reached`.

## Сообщения этапа 6 (чат, сессии, реконнект)

### Клиент → сервер

| t | поля | смысл |
|---|---|---|
| `RESUME` | `sessionId:str` | восстановить сессию; может быть первым сообщением вместо `HELLO` |
| `CHAT` | `scope:"global"\|"player"`, `to?:int`, `text:str` | сообщение чата |

### Сервер → клиент

| t | поля | смысл |
|---|---|---|
| `SNAPSHOT` | `state:State`, `yourDraft:[Order]`, `submitted:bool` | полное состояние при реконнекте |
| `CONNECTION` | `playerId:int`, `connected:bool` | игрок отключился или вернулся |
| `CHAT` | `from:int`, `scope:str`, `text:str` | сообщение чата |

### RESUME

Успешный `RESUME` начинается с `WELCOME` (тот же `sessionId` и `playerId`), затем:

- в игре: `SNAPSHOT`; при фазе `ORDERS` дополнительно `PHASE_CHANGE` и `READY_STATE`;
  при фазе `FINISHED` — `GAME_OVER`;
- в лобби: `ROOM_UPDATE` всем участникам;
- вне комнаты: только `WELCOME`.

`CONNECTION{connected:false}` уходит остальным участникам комнаты сразу при обрыве,
`CONNECTION{connected:true}` — после возврата. В лобби вдобавок рассылается
`ROOM_UPDATE` с актуальным флагом `connected`.

Сессия живёт **120 секунд** после обрыва, место в комнате сохраняется. В лобби после
истечения срока место освобождается; в идущей игре место и `playerId` остаются,
отсутствующий игрок не сдаёт приказы (`HOLD`). Если в комнате не осталось подключённых
игроков, она живёт **300 секунд**, затем удаляется. Просроченный `RESUME` возвращает
`ERROR SESSION_EXPIRED`.

### Чат

`scope = "global"` — сообщение получают все подключённые игроки, включая отправителя.
`scope = "player"` — получатель `to` и отправитель (эхо); `to` обязан быть подключён,
иначе `ERROR BAD_PROTOCOL`. `text` — 1..300 байт UTF-8, иначе `ERROR BAD_PROTOCOL`.
Содержимое чата в лог не пишется, только факт и длина.

Лимит сообщений: burst 30, пополнение 20 сообщений в секунду. При превышении —
`ERROR RATE_LIMITED` с `id` запроса; соединение не закрывается.

### Пример

```text
A: {"t":"CHAT","id":5,"scope":"global","text":"привет"}
A,B,C: {"t":"CHAT","id":0,"from":0,"scope":"global","text":"привет"}
A: {"t":"CHAT","id":6,"scope":"player","to":1,"text":"только тебе"}
A: {"t":"CHAT","id":0,"from":0,"scope":"player","text":"только тебе"}
B: {"t":"CHAT","id":0,"from":0,"scope":"player","text":"только тебе"}
B: (обрыв соединения)
A,C: {"t":"CONNECTION","id":0,"playerId":1,"connected":false}
B: {"t":"RESUME","id":1,"sessionId":"6f1c0a9d4b2e47f8a3c5d6e7f8091a2b"}
B: {"t":"WELCOME","id":1,"sessionId":"6f1c0a9d…","playerId":1,"protocol":1}
B: {"t":"SNAPSHOT","id":0,"state":{...},"yourDraft":[],"submitted":true}
B: {"t":"PHASE_CHANGE","id":0,"phase":"ORDERS","round":1,"deadlineMs":1764300000000}
B: {"t":"READY_STATE","id":0,"mask":[1],"total":2}
A,C: {"t":"CONNECTION","id":0,"playerId":1,"connected":true}
```

## Пример реального лога

Фрагмент `server.log` после нагрузочного прогона `scripts/load_test.py --bots 8 --rooms 2`
(две комнаты по четыре бота, по 20 раундов; всего 405 строк). Первое соединение —
проверка готовности порта, поэтому оно сразу закрывается.

```text
2026-11-28 15:39:27 INFO server listening on 0.0.0.0:58629
2026-11-28 15:39:28 INFO [1] connected from 127.0.0.1:58635
2026-11-28 15:39:28 INFO [1] disconnected
2026-11-28 15:39:28 INFO [2] connected from 127.0.0.1:58636
2026-11-28 15:39:28 INFO [2] recv HELLO id=1
2026-11-28 15:39:28 INFO [0] hello nickname=bot1 session=139d13b647887d0e0f41ba2f339646d0
2026-11-28 15:39:28 INFO [HFVXHM] [0] room created name=bots-bot1 maxPlayers=4 timeout=60
2026-11-28 15:39:28 INFO [4SMABR] [1] room created name=bots-bot2 maxPlayers=4 timeout=60
2026-11-28 15:39:28 INFO [HFVXHM] round 1 resolved, events=27
2026-11-28 15:39:28 INFO [4SMABR] round 1 resolved, events=28
2026-11-28 15:39:28 INFO [4SMABR] game over winner=3 reason=round_limit
2026-11-28 15:39:28 INFO [HFVXHM] game over winner=2 reason=round_limit
```

Формат строки: `YYYY-MM-DD HH:MM:SS LEVEL [room] [player] message`. `sessionId`
и id комнат случайны, тексты чата в лог не пишутся. Полный лог в репозиторий
не кладётся — он воспроизводится командой нагрузки.
