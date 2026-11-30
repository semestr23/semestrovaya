import type { ReactNode } from 'react';
import type { DesignSystem, Page, SlideMeta } from '@open-slide/core';

export const design: DesignSystem = {
  palette: { bg: '#26222B', text: '#F9FFFF', accent: '#6CC349' },
  fonts: {
    display: '"Pixelify Sans", "Press Start 2P", monospace',
    body: '"Handjet", "VT323", "Courier New", monospace',
  },
  typeScale: { hero: 132, body: 44 },
  radius: 0,
};

const FONT_HREF =
  'https://fonts.googleapis.com/css2?family=Pixelify+Sans:wght@400;600;700&family=Handjet:wght@400;500;700&display=swap';
const FONT_LINK_ID = 'osd-webfont-deck-ses_e5ddea18eb7ffehfs3e4lQ3gzQ1n';
if (typeof document !== 'undefined') {
  let fontLink = document.getElementById(FONT_LINK_ID) as HTMLLinkElement | null;
  if (!fontLink) {
    fontLink = document.createElement('link');
    fontLink.id = FONT_LINK_ID;
    fontLink.rel = 'stylesheet';
    document.head.appendChild(fontLink);
  }
  if (fontLink.href !== FONT_HREF) fontLink.href = FONT_HREF;
}

const C = {
  bg: '#26222B',
  text: '#F9FFFF',
  accent: '#6CC349',
  accentDark: '#3E7A2E',
  dirt: '#7A5333',
  dirtDark: '#553A23',
  stone: '#8A8A8A',
  panel: '#313036',
  muted: '#9C9D97',
  gold: '#FCDC5D',
  redstone: '#E03C32',
  obsidian: '#140C20',
  portal: '#A24CF0',
} as const;

const raised = {
  boxShadow:
    'inset 4px 4px 0 rgba(255,255,255,0.20), inset -5px -5px 0 rgba(0,0,0,0.45)',
} as const;

const recessed = {
  boxShadow:
    'inset -4px -4px 0 rgba(255,255,255,0.08), inset 4px 4px 0 rgba(0,0,0,0.55)',
} as const;

const display = 'var(--osd-font-display)';
const body = 'var(--osd-font-body)';

const fill = {
  width: '100%',
  height: '100%',
  position: 'absolute',
  top: 0,
  left: 0,
  overflow: 'hidden',
  background: 'var(--osd-bg)',
  color: 'var(--osd-text)',
} as const;

const shade = (hex: string, step: number) => {
  const n = Number.parseInt(hex.slice(1), 16);
  const amt = step * 16;
  const c = (v: number) => Math.max(0, Math.min(255, v));
  return `rgb(${c(((n >> 16) & 255) + amt)}, ${c(((n >> 8) & 255) + amt)}, ${c(
    (n & 255) + amt,
  )})`;
};

const BLOCK_NOISE = [
  1, -1, 0, 1, 0, -1,
  0, 1, -1, 0, 1, 0,
  -1, 0, 1, -1, 0, 1,
  1, 0, -1, 1, -1, 0,
  0, 1, 0, -1, 1, 0,
  -1, 0, 1, 0, -1, 1,
];

const GrassBlock = ({ size = 96 }: { size?: number }) => (
  <div
    style={{
      width: size,
      height: size,
      display: 'grid',
      gridTemplateColumns: 'repeat(6, 1fr)',
      gridTemplateRows: 'repeat(6, 1fr)',
      imageRendering: 'pixelated',
      ...raised,
    }}
  >
    {BLOCK_NOISE.map((lvl, i) => (
      <div
        key={i}
        style={{ background: shade(i < 12 ? C.accent : C.dirt, lvl) }}
      />
    ))}
  </div>
);

const StoneBlock = ({ size = 96 }: { size?: number }) => (
  <div
    style={{
      width: size,
      height: size,
      display: 'grid',
      gridTemplateColumns: 'repeat(6, 1fr)',
      gridTemplateRows: 'repeat(6, 1fr)',
      imageRendering: 'pixelated',
      ...raised,
    }}
  >
    {BLOCK_NOISE.map((lvl, i) => (
      <div key={i} style={{ background: shade(C.stone, lvl) }} />
    ))}
  </div>
);

const Eyebrow = ({ children }: { children: ReactNode }) => (
  <div
    style={{
      display: 'inline-block',
      alignSelf: 'flex-start',
      fontFamily: display,
      fontSize: 20,
      letterSpacing: '0.06em',
      textTransform: 'uppercase',
      color: C.gold,
      background: C.panel,
      padding: '12px 18px',
      ...raised,
    }}
  >
    {children}
  </div>
);

const Title = ({ children }: { children: ReactNode }) => (
  <h1
    style={{
      fontFamily: display,
      fontSize: 132,
      fontWeight: 400,
      lineHeight: 1.04,
      letterSpacing: 0,
      margin: 0,
      color: C.accent,
      textShadow: '5px 5px 0 #3E7A2E, 10px 10px 0 #000',
    }}
  >
    {children}
  </h1>
);

const Heading = ({ children }: { children: ReactNode }) => (
  <h2
    style={{
      fontFamily: display,
      fontSize: 60,
      fontWeight: 400,
      lineHeight: 1.2,
      margin: 0,
      color: C.text,
    }}
  >
    {children}
  </h2>
);

const Footer = () => (
  <div
    style={{
      position: 'absolute',
      left: 120,
      right: 120,
      bottom: 44,
      display: 'flex',
      justifyContent: 'space-between',
      alignItems: 'center',
      fontFamily: display,
      fontSize: 16,
      color: C.muted,
    }}
  >
    <span style={{ display: 'inline-flex', alignItems: 'center', gap: 12 }}>
      <GrassBlock size={26} />
      <span>RISK-LITE</span>
    </span>
    <span style={{ fontFamily: body, fontSize: 24, color: C.muted }}>
      защита проекта · C++17
    </span>
  </div>
);

const Frame = ({ children }: { children: ReactNode }) => (
  <div
    style={{
      ...fill,
      fontFamily: body,
      padding: '104px 120px 150px',
      display: 'flex',
      flexDirection: 'column',
      justifyContent: 'center',
      gap: 20,
    }}
  >
    {children}
    <Footer />
  </div>
);

const Card = ({
  label,
  title,
  children,
  accent = C.accent,
}: {
  label: string;
  title: string;
  children: ReactNode;
  accent?: string;
}) => (
  <div
    style={{
      background: C.panel,
      padding: '28px 30px 32px',
      display: 'flex',
      flexDirection: 'column',
      gap: 16,
      ...raised,
    }}
  >
    <span
      style={{
        fontFamily: display,
        fontSize: 18,
        letterSpacing: '0.06em',
        color: accent,
      }}
    >
      {label}
    </span>
    <span
      style={{
        fontFamily: display,
        fontSize: 34,
        lineHeight: 1.2,
        color: C.text,
      }}
    >
      {title}
    </span>
    <p style={{ margin: 0, fontSize: 32, lineHeight: 1.36, color: C.muted }}>
      {children}
    </p>
  </div>
);

const ownerColor = (owner: string) => {
  if (owner === 'A') return C.accent;
  if (owner === 'B') return C.gold;
  if (owner === 'C') return C.portal;
  if (owner === 'D') return C.redstone;
  return C.muted;
};

const Cell = ({
  id,
  owner,
  army,
}: {
  id: number;
  owner: string;
  army: number;
}) => (
  <div
    style={{
      width: 92,
      height: 92,
      background: C.obsidian,
      display: 'flex',
      flexDirection: 'column',
      alignItems: 'center',
      justifyContent: 'center',
      gap: 2,
      ...recessed,
    }}
  >
    <span style={{ fontSize: 22, color: C.muted, lineHeight: 1 }}>
      {String(id).padStart(2, '0')}
    </span>
    <span
      style={{
        fontFamily: display,
        fontSize: 24,
        lineHeight: 1.1,
        color: ownerColor(owner),
      }}
    >
      {owner}
      {army}
    </span>
  </div>
);

const Cover: Page = () => (
  <div
    style={{
      ...fill,
      fontFamily: body,
      padding: 120,
      display: 'flex',
      flexDirection: 'column',
      justifyContent: 'center',
    }}
  >
    <div style={{ display: 'flex', alignItems: 'center', gap: 40 }}>
      <div style={{ display: 'flex', flexDirection: 'column', gap: 32 }}>
        <Eyebrow>семестровый проект · сети</Eyebrow>
        <Title>RISK-LITE</Title>
        <p style={{ margin: 0, fontSize: 46, lineHeight: 1.3, color: C.text }}>
          Сетевая пошаговая стратегия с одновременными приказами
        </p>
        <p style={{ margin: 0, fontSize: 34, lineHeight: 1.3, color: C.muted }}>
          Ядро на C++17 · сервер на standalone Asio · клиент на Python
        </p>
      </div>
      <div
        style={{
          position: 'relative',
          width: 420,
          height: 380,
          flex: '0 0 auto',
        }}
      >
        <div style={{ position: 'absolute', left: 0, top: 0 }}>
          <GrassBlock size={260} />
        </div>
        <div style={{ position: 'absolute', left: 268, top: 196 }}>
          <StoneBlock size={128} />
        </div>
      </div>
    </div>
    <Footer />
  </div>
);

const Task: Page = () => (
  <Frame>
    <Eyebrow>01 · задача</Eyebrow>
    <Heading>ЧТО ТРЕБОВАЛОСЬ</Heading>
    <div
      style={{
        display: 'grid',
        gridTemplateColumns: 'repeat(3, 1fr)',
        gap: 28,
        marginTop: 40,
      }}
    >
      <Card label="ЯДРО" title="Правила и карта">
        Модель C++17 без сети: территории, армии, валидатор приказов и разрешение
        хода.
      </Card>
      <Card label="СЕРВЕР" title="Один поток, TCP">
        Asio, комнаты на 2–4 игрока, раунды, сессии и восстановление после
        обрыва.
      </Card>
      <Card label="КЛИЕНТ" title="Консольный Python">
        Только стандартная библиотека: лобби, карта в терминале, приказы и чат.
      </Card>
    </div>
  </Frame>
);

const Rules: Page = () => (
  <Frame>
    <Eyebrow>02 · правила</Eyebrow>
    <Heading>КАРТА И ПРИКАЗЫ</Heading>
    <div style={{ display: 'flex', gap: 64, marginTop: 36 }}>
      <div style={{ display: 'flex', flexDirection: 'column', gap: 14 }}>
        <div
          style={{
            display: 'grid',
            gridTemplateColumns: 'repeat(4, 92px)',
            gap: 10,
          }}
        >
          <Cell id={0} owner="A" army={5} />
          <Cell id={1} owner="-" army={2} />
          <Cell id={2} owner="D" army={3} />
          <Cell id={3} owner="B" army={4} />
          <Cell id={4} owner="C" army={3} />
          <Cell id={5} owner="A" army={4} />
          <Cell id={6} owner="-" army={2} />
          <Cell id={7} owner="B" army={5} />
          <Cell id={8} owner="D" army={5} />
          <Cell id={9} owner="-" army={2} />
          <Cell id={10} owner="A" army={3} />
          <Cell id={11} owner="C" army={4} />
          <Cell id={12} owner="B" army={3} />
          <Cell id={13} owner="D" army={4} />
          <Cell id={14} owner="-" army={2} />
          <Cell id={15} owner="C" army={5} />
        </div>
        <span style={{ fontSize: 26, color: C.muted }}>
          Сетка 4×4, 28 связей, четыре диагонали
        </span>
      </div>
      <div style={{ display: 'flex', flexDirection: 'column', gap: 22 }}>
        <span
          style={{
            fontFamily: display,
            fontSize: 22,
            color: C.accent,
            letterSpacing: '0.06em',
          }}
        >
          ПРИКАЗЫ
        </span>
        <span style={{ fontSize: 34, color: C.text, lineHeight: 1.2 }}>
          A 5 1 4 — атака: откуда, куда, сила
        </span>
        <span style={{ fontSize: 34, color: C.text, lineHeight: 1.2 }}>
          S 5 1 — поддержка соседа
        </span>
        <span style={{ fontSize: 34, color: C.text, lineHeight: 1.2 }}>
          H 7 — удержание территории
        </span>
        <div
          style={{
            height: 4,
            background: C.accentDark,
            margin: '12px 0',
            width: 520,
          }}
        />
        <span style={{ fontSize: 32, color: C.muted, lineHeight: 1.3 }}>
          Армия на клетке не больше 20, доход равен числу территорий,
          партия идёт до 20 раундов.
        </span>
        <span style={{ fontSize: 32, color: C.muted, lineHeight: 1.3 }}>
          Победа — перевес по территориям, ничья — равный счёт.
        </span>
      </div>
    </div>
  </Frame>
);

const Architecture: Page = () => (
  <Frame>
    <Eyebrow>03 · устройство</Eyebrow>
    <Heading>ТРИ УРОВНЯ</Heading>
    <div
      style={{
        display: 'flex',
        flexDirection: 'column',
        gap: 20,
        marginTop: 40,
      }}
    >
      <div
        style={{
          background: C.panel,
          padding: '26px 32px',
          display: 'flex',
          alignItems: 'center',
          gap: 40,
          ...raised,
        }}
      >
        <span style={{ fontFamily: display, fontSize: 30, color: C.accent, width: 210 }}>
          CORE
        </span>
        <span style={{ fontSize: 34, color: C.text }}>
          Типы, карта, правила, resolve() — без сети и ввода-вывода
        </span>
      </div>
      <div
        style={{
          background: C.panel,
          padding: '26px 32px',
          display: 'flex',
          alignItems: 'center',
          gap: 40,
          ...raised,
        }}
      >
        <span style={{ fontFamily: display, fontSize: 30, color: C.gold, width: 210 }}>
          SERVER
        </span>
        <span style={{ fontSize: 34, color: C.text }}>
          Фрейминг, комнаты, фазы раунда, сессии, rate limit
        </span>
      </div>
      <div
        style={{
          background: C.panel,
          padding: '26px 32px',
          display: 'flex',
          alignItems: 'center',
          gap: 40,
          ...raised,
        }}
      >
        <span style={{ fontFamily: display, fontSize: 30, color: C.portal, width: 210 }}>
          CLIENT
        </span>
        <span style={{ fontSize: 34, color: C.text }}>
          Сеть, лобби, карта, приказы, события, реконнект
        </span>
      </div>
    </div>
    <span style={{ fontSize: 30, color: C.muted, marginTop: 26 }}>
      Ядро не знает о сети: сервер лишь передаёт ему приказы и рассылает результат.
    </span>
  </Frame>
);

const Protocol: Page = () => (
  <Frame>
    <Eyebrow>04 · протокол</Eyebrow>
    <Heading>КАДР И СООБЩЕНИЯ</Heading>
    <div
      style={{
        display: 'flex',
        alignItems: 'center',
        gap: 24,
        marginTop: 44,
      }}
    >
      <div
        style={{
          background: C.dirt,
          padding: '26px 34px',
          fontFamily: display,
          fontSize: 30,
          color: C.text,
          ...raised,
        }}
      >
        ДЛИНА · 4 БАЙТА
      </div>
      <span style={{ fontSize: 40, color: C.accent }}>+</span>
      <div
        style={{
          background: C.panel,
          padding: '26px 34px',
          fontFamily: display,
          fontSize: 30,
          color: C.gold,
          ...raised,
        }}
      >
        JSON
      </div>
      <span style={{ fontSize: 32, color: C.muted, marginLeft: 16 }}>
        big-endian, до 64 КиБ на кадр
      </span>
    </div>
    <div
      style={{
        display: 'flex',
        flexDirection: 'column',
        gap: 18,
        marginTop: 44,
      }}
    >
      <span style={{ fontSize: 34, color: C.text }}>
        Обязательные поля t и id: тип сообщения и идентификатор запроса
      </span>
      <span style={{ fontSize: 34, color: C.text }}>
        Первым идёт HELLO, иначе ERROR{'{'}BAD_PROTOCOL{'}'}
      </span>
      <span style={{ fontSize: 34, color: C.text }}>
        Лобби, игра, чат, служебные: всего двадцать с лишним типов
      </span>
      <span style={{ fontSize: 34, color: C.text }}>
        Любая ошибка приходит как ERROR с кодом и пояснением
      </span>
    </div>
  </Frame>
);

const Round: Page = () => (
  <Frame>
    <Eyebrow>05 · раунд</Eyebrow>
    <Heading>ЦИКЛ ПАРТИИ</Heading>
    <div
      style={{
        display: 'flex',
        alignItems: 'center',
        gap: 28,
        marginTop: 56,
      }}
    >
      <div
        style={{
          background: C.panel,
          padding: '32px 36px',
          width: 420,
          ...raised,
        }}
      >
        <div style={{ fontFamily: display, fontSize: 28, color: C.accent }}>
          ORDERS
        </div>
        <p style={{ margin: '14px 0 0', fontSize: 30, color: C.muted }}>
          Дедлайн 30–60 секунд, приказы можно менять
        </p>
      </div>
      <span style={{ fontSize: 44, color: C.accent }}>▶</span>
      <div
        style={{
          background: C.panel,
          padding: '32px 36px',
          width: 420,
          ...raised,
        }}
      >
        <div style={{ fontFamily: display, fontSize: 28, color: C.gold }}>
          RESOLUTION
        </div>
        <p style={{ margin: '14px 0 0', fontSize: 30, color: C.muted }}>
          Бои, переход территорий, доход, READY_STATE
        </p>
      </div>
      <span style={{ fontSize: 44, color: C.accent }}>▶</span>
      <div
        style={{
          background: C.panel,
          padding: '32px 36px',
          width: 420,
          ...raised,
        }}
      >
        <div style={{ fontFamily: display, fontSize: 28, color: C.portal }}>
          GAME_OVER
        </div>
        <p style={{ margin: '14px 0 0', fontSize: 30, color: C.muted }}>
          Двадцатый раунд или перевес по территориям
        </p>
      </div>
    </div>
    <div
      style={{
        display: 'flex',
        flexDirection: 'column',
        gap: 16,
        marginTop: 56,
      }}
    >
      <span style={{ fontSize: 34, color: C.text }}>
        Молчание к дедлайну считается приказом HOLD
      </span>
      <span style={{ fontSize: 34, color: C.text }}>
        Все сдали — раунд разрешается сразу, без ожидания таймера
      </span>
    </div>
  </Frame>
);

const Resolve: Page = () => (
  <Frame>
    <Eyebrow>06 · ядро</Eyebrow>
    <Heading>РАЗРЕШЕНИЕ ХОДА</Heading>
    <div
      style={{
        display: 'flex',
        flexDirection: 'column',
        gap: 18,
        marginTop: 40,
      }}
    >
      <div style={{ display: 'flex', alignItems: 'center', gap: 24 }}>
        <span
          style={{
            width: 72,
            height: 72,
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            fontFamily: display,
            fontSize: 28,
            color: C.bg,
            background: C.accent,
            ...raised,
          }}
        >
          01
        </span>
        <span style={{ fontSize: 34, color: C.text }}>
          Собрать силы: гарнизоны, атаки и поддержки на текущий раунд
        </span>
      </div>
      <div style={{ display: 'flex', alignItems: 'center', gap: 24 }}>
        <span
          style={{
            width: 72,
            height: 72,
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            fontFamily: display,
            fontSize: 28,
            color: C.bg,
            background: C.accent,
            ...raised,
          }}
        >
          02
        </span>
        <span style={{ fontSize: 34, color: C.text }}>
          Обрезать поддержку по полной армии — до разрешения боёв
        </span>
      </div>
      <div style={{ display: 'flex', alignItems: 'center', gap: 24 }}>
        <span
          style={{
            width: 72,
            height: 72,
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            fontFamily: display,
            fontSize: 28,
            color: C.bg,
            background: C.accent,
            ...raised,
          }}
        >
          03
        </span>
        <span style={{ fontSize: 34, color: C.text }}>
          Сравнить силу атаки с обороной, которую даёт гарнизон
        </span>
      </div>
      <div style={{ display: 'flex', alignItems: 'center', gap: 24 }}>
        <span
          style={{
            width: 72,
            height: 72,
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            fontFamily: display,
            fontSize: 28,
            color: C.bg,
            background: C.accent,
            ...raised,
          }}
        >
          04
        </span>
        <span style={{ fontSize: 34, color: C.text }}>
          Применить потери и сменить владельца при успехе, помня лимит 20
        </span>
      </div>
      <div style={{ display: 'flex', alignItems: 'center', gap: 24 }}>
        <span
          style={{
            width: 72,
            height: 72,
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            fontFamily: display,
            fontSize: 28,
            color: C.bg,
            background: C.accent,
            ...raised,
          }}
        >
          05
        </span>
        <span style={{ fontSize: 34, color: C.text }}>
          Начислить доход по числу территорий и раздать подкрепления
        </span>
      </div>
    </div>
  </Frame>
);

const Reliability: Page = () => (
  <Frame>
    <Eyebrow>07 · надёжность</Eyebrow>
    <Heading>ОБРЫВ И ВОЗВРАТ</Heading>
    <div
      style={{
        display: 'grid',
        gridTemplateColumns: 'repeat(3, 1fr)',
        gap: 28,
        marginTop: 44,
      }}
    >
      <Card label="СЕССИЯ" title="120 секунд" accent={C.gold}>
        Место в лобби освобождается, в идущей игре сохраняется.
      </Card>
      <Card label="ВОЗВРАТ" title="RESUME → SNAPSHOT">
        Клиент до десяти раз пробует вход и получает полное состояние с
        черновиком приказов.
      </Card>
      <Card label="КОМНАТА" title="300 секунд" accent={C.redstone}>
        Пустая комната удаляется, если все игроки отключились.
      </Card>
    </div>
    <div
      style={{
        marginTop: 34,
        background: C.obsidian,
        padding: '22px 28px',
        fontSize: 32,
        color: C.text,
        ...recessed,
      }}
    >
      Rate limit: burst 30 сообщений, пополнение 20 в секунду на соединение
    </div>
  </Frame>
);

const Tests: Page = () => (
  <Frame>
    <Eyebrow>08 · проверка</Eyebrow>
    <Heading>ТЕСТЫ</Heading>
    <div
      style={{
        display: 'flex',
        flexDirection: 'column',
        gap: 0,
        marginTop: 36,
      }}
    >
      <div
        style={{
          display: 'flex',
          justifyContent: 'space-between',
          alignItems: 'baseline',
          padding: '26px 0',
          borderBottom: `2px solid ${C.panel}`,
        }}
      >
        <span style={{ fontFamily: display, fontSize: 30, color: C.accent }}>
          doctest · core
        </span>
        <span style={{ fontSize: 36, color: C.text }}>
          35 кейсов, 672 проверки
        </span>
      </div>
      <div
        style={{
          display: 'flex',
          justifyContent: 'space-between',
          alignItems: 'baseline',
          padding: '26px 0',
          borderBottom: `2px solid ${C.panel}`,
        }}
      >
        <span style={{ fontFamily: display, fontSize: 30, color: C.gold }}>
          doctest · server
        </span>
        <span style={{ fontSize: 36, color: C.text }}>
          40 кейсов, 483 проверки
        </span>
      </div>
      <div
        style={{
          display: 'flex',
          justifyContent: 'space-between',
          alignItems: 'baseline',
          padding: '26px 0',
          borderBottom: `2px solid ${C.panel}`,
        }}
      >
        <span style={{ fontFamily: display, fontSize: 30, color: C.portal }}>
          ctest
        </span>
        <span style={{ fontSize: 36, color: C.text }}>2 из 2 наборов зелёные</span>
      </div>
      <div
        style={{
          display: 'flex',
          justifyContent: 'space-between',
          alignItems: 'baseline',
          padding: '26px 0',
        }}
      >
        <span style={{ fontFamily: display, fontSize: 30, color: C.stone }}>
          интеграция
        </span>
        <span style={{ fontSize: 36, color: C.text }}>
          6 сценариев: лобби, раунды, чат, реконнект, клиент
        </span>
      </div>
    </div>
  </Frame>
);

const Load: Page = () => (
  <Frame>
    <Eyebrow>09 · нагрузка</Eyebrow>
    <Heading>ВОСЕМЬ БОТОВ, НОЛЬ ОШИБОК</Heading>
    <div
      style={{
        display: 'grid',
        gridTemplateColumns: 'repeat(4, 1fr)',
        gap: 26,
        marginTop: 48,
      }}
    >
      <div style={{ background: C.panel, padding: '28px 28px 32px', ...raised }}>
        <div style={{ fontFamily: display, fontSize: 84, color: C.accent }}>8</div>
        <div style={{ fontSize: 30, color: C.muted }}>ботов в двух комнатах</div>
      </div>
      <div style={{ background: C.panel, padding: '28px 28px 32px', ...raised }}>
        <div style={{ fontFamily: display, fontSize: 84, color: C.gold }}>160</div>
        <div style={{ fontSize: 30, color: C.muted }}>разрешённых раундов</div>
      </div>
      <div style={{ background: C.panel, padding: '28px 28px 32px', ...raised }}>
        <div style={{ fontFamily: display, fontSize: 84, color: C.portal }}>387</div>
        <div style={{ fontSize: 30, color: C.muted }}>приказов от ботов</div>
      </div>
      <div style={{ background: C.panel, padding: '28px 28px 32px', ...raised }}>
        <div style={{ fontFamily: display, fontSize: 84, color: C.redstone }}>0</div>
        <div style={{ fontSize: 30, color: C.muted }}>ошибок в логе сервера</div>
      </div>
    </div>
    <div
      style={{
        marginTop: 40,
        background: C.obsidian,
        padding: '24px 28px',
        fontFamily: display,
        fontSize: 22,
        color: C.accent,
        ...recessed,
      }}
    >
      BOTS_SUMMARY bots=8 rooms=2 games_over=8 rounds=160 orders=387 errors=0
    </div>
  </Frame>
);

const Decisions: Page = () => (
  <Frame>
    <Eyebrow>10 · решения</Eyebrow>
    <Heading>ЧТО РЕШИЛИ И ПОЧЕМУ</Heading>
    <div
      style={{
        display: 'grid',
        gridTemplateColumns: 'repeat(3, 1fr)',
        gap: 28,
        marginTop: 40,
      }}
    >
      <Card label="Д-3 · ОБОРОНА" title="После ухода">
        Оборона считается по гарнизону, который остался, иначе взаимная атака
        невозможна.
      </Card>
      <Card label="Д-31 · СЕССИЯ" title="120 секунд" accent={C.gold}>
        Место освобождается в лобби, но не в игре: RESUME возвращает SNAPSHOT.
      </Card>
      <Card label="Д-42 · ФИНАЛ" title="Выход после конца" accent={C.redstone}>
        LEAVE_ROOM разрешён в фазе FINISHED и запрещён во время приказов.
      </Card>
    </div>
    <span style={{ fontSize: 30, color: C.muted, marginTop: 30 }}>
      Все 47 решений записаны в docs/DECISIONS.md: с причиной и ценой выбора.
    </span>
  </Frame>
);

const Results: Page = () => (
  <Frame>
    <Eyebrow>11 · итоги</Eyebrow>
    <Heading>ЧТО ПОЛУЧИЛОСЬ</Heading>
    <div
      style={{
        display: 'grid',
        gridTemplateColumns: 'repeat(3, 1fr)',
        gap: 28,
        marginTop: 40,
      }}
    >
      <Card label="ГОТОВО" title="Восемь этапов">
        Ядро, сервер, клиент, боты, нагрузочный тест и документация.
      </Card>
      <Card label="НАДЁЖНОСТЬ" title="Ноль ошибок" accent={C.gold}>
        8 ботов, 160 раундов, 387 приказов — ни одной строки ERROR в логе.
      </Card>
      <Card label="ДАЛЬШЕ" title="Расширения" accent={C.portal}>
        Ручные подкрепления, карты другого размера, туман войны, реплеи.
      </Card>
    </div>
    <div
      style={{
        marginTop: 36,
        display: 'flex',
        alignItems: 'center',
        gap: 24,
        background: C.panel,
        padding: '24px 30px',
        ...raised,
      }}
    >
      <StoneBlock size={64} />
      <span style={{ fontSize: 34, color: C.text }}>
        Вопросы — по архитектуре, протоколу и разрешению хода
      </span>
    </div>
  </Frame>
);

export const meta: SlideMeta = {
  title: 'Risk-lite: сетевая пошаговая стратегия',
  theme: 'minecraft',
  createdAt: '2026-11-28T11:07:12Z',
};

export default [
  Cover,
  Task,
  Rules,
  Architecture,
  Protocol,
  Round,
  Resolve,
  Reliability,
  Tests,
  Load,
  Decisions,
  Results,
] satisfies Page[];

export const notes: (string | undefined)[] = [
  `Добрый день. Тема семестрового проекта — Risk-lite: сетевая пошаговая стратегия, где все игроки отдают приказы одновременно и не видят чужих ходов до разрешения раунда.
Игровое ядро написано на C++17, сервер — однопоточный TCP на standalone Asio, клиент — консольная программа на Python, только стандартная библиотека.
Проект шёл восемь этапов: от скелета сборки до ботов и нагрузочного теста. Сейчас покажу, что получилось и как это проверено.`,

  `Сначала требования. Правила игры нужно было вынести в отдельную библиотеку, которая ничего не знает про сеть и файлы: так ядро тестируется обычными unit-тестами, без запуска сервера.
Сервер отвечает за транспорт, комнаты, фазы раунда и сессии. Он однопоточный: без блокировок и без гонок, вся логика — в одном event loop Asio.
Клиент — консольный Python. Ограничение «только стандартная библиотека» сделано намеренно: проверяется, что протокол достаточно прост и не требует тяжёлых SDK.`,

  `Карта — сетка четыре на четыре, двадцать восемь связей, в том числе четыре диагонали. Каждый игрок начинает с тремя территориями, остальные нейтральные.
Приказов три: атака указывает откуда, куда и какой силой, поддержка усиливает соседа, удержание просто сохраняет армию.
Армия на клетке ограничена двадцатью, доход равен числу территорий, партия идёт до двадцатого раунда. Победа — по перевесу территорий.
На экране пример состояния: буквы A–D — игроки, прочерк — нейтраль, цифра рядом с буквой — армия.`,

  `Архитектура — три уровня. Ядро содержит типы, карту, валидатор приказов и функцию разрешения хода. Оно не подключает сеть и не пишет в файлы, поэтому его можно проверить целиком в тестах.
Сервер занимается фреймингом, комнатами, фазами раунда, сессиями и лимитами. Он передаёт приказы в ядро и рассылает результат игрокам.
Клиент отвечает за сеть, лобби, отрисовку карты в терминале и реконнект.
Ключевая мысль: правила живут в одном месте, а сервер — только транспорт и расписание.`,

  `Протокол — TCP и простой кадр: четыре байта длины в big-endian, затем JSON. Максимум шестьдесят четыре килобайта на кадр, иначе ошибка FRAME_TOO_LARGE.
В каждом сообщении обязательны поле t — тип — и id — идентификатор запроса, чтобы ответ можно было сопоставить с запросом.
Первым обязательно идёт HELLO: если клиент молчит, сервер отвечает ошибкой BAD_PROTOCOL.
Все ошибки приходят одним сообщением ERROR с кодом и пояснением, поэтому клиенту не нужно угадывать причину.`,

  `Партия — это цикл из двух фаз. В ORDERS игроки присылают приказы, дедлайн тридцать–шестьдесят секунд, приказы можно менять до конца фазы.
Когда все нажали «готов», раунд разрешается сразу, не дожидаясь таймера — это сильно ускоряет демонстрацию.
Если игрок молчит к дедлайну, его приказы считаются HOLD: армия остаётся на месте.
RESOLUTION присылает события боёв, доход и новое состояние, а после двадцатого раунда или перевеса приходит GAME_OVER.`,

  `Разрешение хода — самая содержательная часть ядра, и в нём пять шагов.
Сначала собираются силы: гарнизоны, атаки и поддержки на текущий раунд. Затем обрезается поддержка, если поддерживающая армия не дожила до конца раунда — причём считается полная армия, а не остаток.
Дальше сила атаки сравнивается с обороной, которую даёт гарнизон. Потери применяются, при успехе территория меняет владельца, но с учётом лимита двадцать.
Последний шаг — доход по числу территорий и подкрепления. Такая последовательность детерминирована: одинаковые приказы всегда дают одинаковый результат, и это проверено тестами.`,

  `Отдельно про надёжность, потому что обрыв связи — обычное дело.
Сессия живёт сто двадцать секунд. В лобби место освобождается, а в идущей игре сохраняется: игрок возвращается через RESUME и получает SNAPSHOT с полным состоянием и черновиком приказов.
Клиент сам пытается восстановиться, до десяти попыток подряд.
Если все игроки отключились, комната удаляется через триста секунд, чтобы сервер не копил мусор.
Плюс rate limit: burst тридцать сообщений и пополнение двадцать в секунду на соединение.`,

  `Теперь проверка. Ядро покрыто doctest: тридцать пять кейсов и шестьсот семьдесят две проверки — карта, валидатор, разрешение хода, границы армий.
Сервер проверен отдельно: сорок кейсов и четыреста восемьдесят три проверки — фрейминг, частичные чтения, слишком большие кадры, некорректный JSON.
ctest собирает оба набора, оба зелёные.
Плюс шесть интеграционных сценариев на живом сервере: лобби на четырёх клиентах, полный игровой цикл, чат и лимиты, реконнект, клиентский API и запуск main.py.`,

  `Нагрузочный тест поднимает сервер и восемь ботов в двух комнатах, ждёт GAME_OVER и проверяет лог.
Результат: восемь партий, сто шестьдесят разрешённых раундов, триста восемьдесят семь приказов и ноль ошибок.
Это не бенчмарк производительности, а проверка устойчивости: сервер выдерживает параллельные комнаты и не теряет сообщения.
Строка BOTS_SUMMARY воспроизводится одной командой из README, её можно запустить при вас.`,

  `Несколько решений, которые стоит объяснить отдельно.
Первое: оборона считается по гарнизону, который остался после ухода атакующих — иначе взаимная атака была бы невозможна, и это противоречило бы правилам.
Второе: сессия сохраняет место в игре, но не в лобби. Так игрок не теряет партию из-за минутного обрыва, и в то же время лобби не блокируется навсегда.
Третье: выход из комнаты разрешён после финала, но запрещён во время приказов, чтобы не ломать раунд.
Все сорок семь решений с причинами лежат в docs/DECISIONS.md.`,

  `Итог: восемь этапов закрыты, ядро, сервер и клиент работают вместе, всё проверено тестами и нагрузкой.
Что можно развивать дальше: ручное распределение подкреплений отдельной фазой, карты другого размера, туман войны, наблюдение за игрой и реплеи.
Спасибо за внимание. Готов ответить на вопросы по архитектуре, протоколу и разрешению хода.`,
];
