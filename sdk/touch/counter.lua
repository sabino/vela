title = "Count"
local n = tonumber(state) or 0
local navy, blue, paper = ui.label, ui.accent, ui.background

function icon()
  rect(0, 0, 80, 80, 0, ui.dark and 0x131923 or blue)
  circle(40, 40, 26, ui.dark and ui.accent or 0xadcfff)
  circle(40, 40, 22, ui.dark and 0x131923 or blue)
  line(29, 40, 51, 40, 6, 0xffffff)
  line(40, 29, 40, 51, 6, 0xffffff)
end

local function change(delta)
  n = math.max(0, n + delta)
  save(tostring(n))
end

function draw(w, h)
  rect(0, 0, w, h, 0, paper)
  local x, y = w/2, h/2
  ui.card(x-260, y-210, 520, 420)
  text("Today", x, y-150, 24, blue, 660)
  text(tostring(n), x, y-36, 96, navy, 700)
  for i=-1,1,2 do
    rect(x+i*112-100, y+65, 200, 90, 45, i==1 and 0x007aff or paper)
    text(i==1 and "+" or "−", x+i*112, y+110, 44, i==1 and 0xffffff or navy, 600)
  end
end

function tap(x, y, w, h)
  local dx, dy = x-w/2, y-h/2
  if dy >= 65 and dy <= 155 and math.abs(dx) >= 12 and math.abs(dx) <= 212 then
    change(dx>0 and 1 or -1)
  end
end

function test()
  for _,s in ipairs({{1024,670},{768,926}}) do
    local w,h = s[1],s[2]
    tap(w/2+112,h/2+110,w,h)
    assert(n==1, "plus")
    tap(w/2-112,h/2+110,w,h)
    tap(w/2-112,h/2+110,w,h)
    assert(n==0, "floor")
  end
end
