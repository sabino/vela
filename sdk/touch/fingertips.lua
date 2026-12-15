title = "Fingertips"
local ink = {0x367bff, 0x27b59b, 0xf18a28, 0xa352ea, 0xfd566e}
local points, count = {}, 0

function icon()
  rect(0, 0, 80, 80, 0, ui.dark and 0x161827 or 0x192047)
  for i, p in ipairs({{25,44}, {42,23}, {55,51}}) do
    circle(p[1], p[2], 12, ink[i])
    circle(p[1], p[2], 5, 0xffffff)
  end
end

function touch(phase, id, x, y, w, h)
  if phase == "end" or phase == "cancel" then
    if points[id] then count = count - 1 end
    points[id] = nil
    return
  end
  if not points[id] then count = count + 1 end
  points[id] = { x / w, y / h }
end

function draw(w,h)
  rect(0,0,w,h,0,ui.background)
  text("Fingertips",w/2,56,23,ui.label,650)
  if count == 0 then
    for i=1,3 do
      local x, y = w/2 + (i-2)*88, h/2 - (i==2 and 60 or 30)
      circle(x,y,38,ink[i])
      circle(x,y,21,ui.background)
    end
    text("Touch anywhere",w/2,h/2+72,29,ui.label,660)
    text("Try up to ten fingers at once",w/2,h/2+111,18,ui.secondary)
  end
  for id, p in pairs(points) do
    local x,y=p[1]*w,p[2]*h
    local color=ink[(id+4)%5+1]
    circle(x,y,49,color)
    circle(x,y,43,ui.surface)
    circle(x,y,24,color)
    text(tostring(id),x,y,18,0xffffff,700)
  end
  text(count .. " of 10",w/2,h-52,20,ui.secondary,570)
end

function test()
  for i=1,10 do touch("begin",i,30*i,250,768,926) end
  assert(count == 10)
  touch("move",2,384,463,768,926)
  assert(count == 10 and points[2][1] == .5)
  for i=10,1,-1 do touch(i%2==0 and "end" or "cancel",i,10,12,768,926) end
  assert(count == 0 and next(points) == nil)
end
