-- A display's style drawing its inputs: green of a destination, red of none
local drawing = ...
local to = reloaded.export_var("to", "")
reloaded.draw.clear(drawing, to ~= "" and {0, 255, 0} or {255, 0, 0})
