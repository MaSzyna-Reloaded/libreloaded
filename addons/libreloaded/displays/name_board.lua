-- A station's name board as the signs of passenger stations are made: white letters on navy, the
-- board 2.5 a high - a the letters' cap height - 0.75 a above and below them and a left and right,
-- the letters spaced a quarter wider than the font's own, never of another size: a name longer than
-- the board is cut at its end. Drawn in Source Sans 3 Semibold, a free
-- humanist sans standing in for the signs' Myriad Pro Semibold. The board is told how wide the name
-- needs it (needed_width), for a board whose middle is repeated to be made as long as its name
local drawing = ...
local width, height = reloaded.draw.size(drawing)
local font = reloaded.draw.load_font("SourceSans3-Semibold.ttf", "gray")
-- the signs' navy, RAL 5003 / PANTONE 295 C, as the guidelines' swatch shows it - their caption's RGB
-- (0, 77, 132) is of neither
local NAVY = {0, 40, 85}
local WHITE = {255, 255, 255}
-- the board's height in a, the margins above and beside the letters in a
local BOARD_HEIGHT = 2.5
local MARGIN_ABOVE = 0.75
local MARGIN_BESIDE = 1.0
-- the font's cap height and ascent of its size (Source Sans 3: 660 and 1024 of 1000 units)
local CAP_HEIGHT = 0.66
local ASCENT = 1.024
-- the space added after each letter, of the size: the letters spaced 25 % wider
local TRACKING = 0.025

local name = reloaded.export_var("station", "")
local a = height / BOARD_HEIGHT

local size = math.floor(a / CAP_HEIGHT)
local letters = {}
local text_width = 0
for _, code in utf8.codes(name) do
    local letter = utf8.char(code)
    local advance = reloaded.draw.text_size(font, letter, size) + math.floor(size * TRACKING)
    table.insert(letters, {letter, advance})
    text_width = text_width + advance
end
local margins = math.floor(2 * MARGIN_BESIDE * a)
reloaded.draw.needed_width(drawing, text_width + margins)
reloaded.draw.clear(drawing, NAVY)
-- the letters' baseline at the cap line's bottom, a under the margin above: the middle of the board
-- centred; a name longer than the board starts at its margin and is cut at its end
local x = math.max(math.floor((width - text_width) / 2), math.floor(MARGIN_BESIDE * a))
local y = math.floor((MARGIN_ABOVE + 1.0) * a - ASCENT * size - (a - CAP_HEIGHT * size) / 2)
for _, item in ipairs(letters) do
    reloaded.draw.text(drawing, x, y, item[1], font, size, WHITE)
    x = x + item[2]
end
