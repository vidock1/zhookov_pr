-- Игровая логика "Тетрис" (платформо-независимая часть).
-- Ядро на C++ вызывает функции ниже и предоставляет таблицу `host`:
--   host.fill(x, y, color)  -- закрасить клетку (color 1..7 - цвет фигуры)

local W, H = 10, 18                      -- размер стакана в клетках

-- Фигуры: 4 клетки {dx, dy} относительно точки вращения.
local SHAPES = {
  { { -1, 0 }, { 0, 0 }, { 1, 0 }, { 2, 0 } },   -- 1: I
  { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } },    -- 2: O (не вращается)
  { { -1, 0 }, { 0, 0 }, { 1, 0 }, { 0, 1 } },   -- 3: T
  { { 0, 0 }, { 1, 0 }, { -1, 1 }, { 0, 1 } },   -- 4: S
  { { -1, 0 }, { 0, 0 }, { 0, 1 }, { 1, 1 } },   -- 5: Z
  { { -1, 0 }, { 0, 0 }, { 1, 0 }, { -1, 1 } },  -- 6: J
  { { -1, 0 }, { 0, 0 }, { 1, 0 }, { 1, 1 } },   -- 7: L
}
local LINE_SCORES = { 0, 100, 300, 500, 800 }   -- очки за 0..4 линии сразу

local PLAYING, OVER = 1, 2
local LEFT, RIGHT, ROTATE, DOWN, DROP = 0, 1, 2, 3, 4   -- команды игрока

local board                            -- board[y * W + x] = 0 (пусто) или 1..7
local kind, cells, px, py              -- текущая фигура
local score, lines, pieces, state

-- Помещается ли фигура `cs` в позицию (x, y)? Клетки выше стакана (y < 0) допустимы.
local function fits(cs, x, y)
  for i = 1, 4 do
    local cx, cy = x + cs[i][1], y + cs[i][2]
    if cx < 0 or cx >= W or cy >= H then return false end
    if cy >= 0 and board[cy * W + cx] ~= 0 then return false end
  end
  return true
end

local function spawn()
  kind = math.random(#SHAPES)
  cells = {}
  for i = 1, 4 do cells[i] = { SHAPES[kind][i][1], SHAPES[kind][i][2] } end
  px, py = W // 2 - 1, 0
  if not fits(cells, px, py) then state = OVER end
end

-- Убирает заполненные ряды, возвращает их число.
local function clear_lines()
  local cleared = 0
  local y = H - 1
  while y >= 0 do
    local full = true
    for x = 0, W - 1 do
      if board[y * W + x] == 0 then full = false; break end
    end
    if full then
      for yy = y, 1, -1 do
        for x = 0, W - 1 do board[yy * W + x] = board[(yy - 1) * W + x] end
      end
      for x = 0, W - 1 do board[x] = 0 end
      cleared = cleared + 1                 -- тот же ряд проверяем ещё раз
    else
      y = y - 1
    end
  end
  return cleared
end

-- Фигура приземлилась: фиксируем её в стакане, убираем линии, берём новую.
local function lock_piece()
  local out = false
  for i = 1, 4 do
    local cx, cy = px + cells[i][1], py + cells[i][2]
    if cy < 0 then out = true else board[cy * W + cx] = kind end
  end
  pieces = pieces + 1
  if out then state = OVER; return end      -- фигура зафиксировалась выше стакана
  local n = clear_lines()
  lines = lines + n
  score = score + LINE_SCORES[n + 1]
  spawn()
end

local function step_down()
  if fits(cells, px, py + 1) then py = py + 1 else lock_piece() end
end

local function rotate()
  if kind == 2 then return end              -- квадрат не вращается
  local r = {}
  for i = 1, 4 do r[i] = { -cells[i][2], cells[i][1] } end
  for _, kick in ipairs({ 0, -1, 1, -2, 2 }) do   -- при упоре в стену пробуем сдвиг
    if fits(r, px + kick, py) then
      cells = r
      px = px + kick
      return
    end
  end
end

function init(seed)
  math.randomseed(seed)
  board = {}
  for i = 0, W * H - 1 do board[i] = 0 end
  score, lines, pieces = 0, 0, 0
  state = PLAYING
  spawn()
end

function input(action)
  if state ~= PLAYING then return end
  if action == LEFT then
    if fits(cells, px - 1, py) then px = px - 1 end
  elseif action == RIGHT then
    if fits(cells, px + 1, py) then px = px + 1 end
  elseif action == ROTATE then
    rotate()
  elseif action == DOWN then
    step_down()
  elseif action == DROP then
    while fits(cells, px, py + 1) do py = py + 1 end
    lock_piece()
  end
end

-- Один шаг гравитации.
function update()
  if state ~= PLAYING then return end
  step_down()
end

function draw()
  for y = 0, H - 1 do
    for x = 0, W - 1 do
      local c = board[y * W + x]
      if c ~= 0 then host.fill(x, y, c) end
    end
  end
  for i = 1, 4 do
    local cx, cy = px + cells[i][1], py + cells[i][2]
    if cy >= 0 then host.fill(cx, cy, kind) end
  end
end

-- Функции для чтения состояния ядром и тестами.
function get_info()
  return W, H, score, lines, state, lines // 10, pieces
end

-- Пауза между шагами гравитации (мс): с ростом уровня игра ускоряется.
function get_delay() return math.max(100, 500 - 40 * (lines // 10)) end

function get_piece()
  return kind, px, py,
    cells[1][1], cells[1][2], cells[2][1], cells[2][2],
    cells[3][1], cells[3][2], cells[4][1], cells[4][2]
end

function get_board()
  local flat = {}
  for i = 0, W * H - 1 do flat[i + 1] = board[i] end
  return flat
end

-- Только для тестов.
function debug_set_piece(k, x, y)
  kind = k
  cells = {}
  for i = 1, 4 do cells[i] = { SHAPES[k][i][1], SHAPES[k][i][2] } end
  px, py = x, y
end

function debug_fill_row(y, gap)            -- заполнить ряд, кроме колонки gap
  for x = 0, W - 1 do
    if x ~= gap then board[y * W + x] = 1 end
  end
end
