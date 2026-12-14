title = "Week"
local ink, muted, paper = ui.label, ui.secondary, ui.background
local habits = {"Walk", "Read", "Stretch"}
local colors = ui.dark and {0x4ce0be,0x76aaff,0xff829a} or {0x008e70,0x276be2,0xe74767}
local days = {"M", "T", "W", "T", "F", "S", "S"}
local marks = state:match("^[01]+$") and #state==21 and state or string.rep("0",21)

function icon()
  rect(0,0,80,80,0,ui.dark and 0x16231e or 0x087769)
  for i=0,2 do
    rect(16,17+i*18,48,10,5,ui.dark and 0x26483c or 0x45b2a0)
    rect(16,17+i*18,48-i*12,10,5,ui.dark and 0x59e9af or 0xe7fff5)
  end
end

local function position(w,h,row,day)
  local width = math.min(w-80,880)
  local size = (width-200)/7
  return (w-width)/2+170+(day-.5)*size, h/2+45+(row-2)*92
end

local function checked(row,day)
  local i=(row-1)*7+day
  return marks:sub(i,i)=="1"
end

function draw(w,h)
  local width=math.min(w-80,880)
  local left=(w-width)/2
  local count=select(2,marks:gsub("1",""))
  rect(0,0,w,h,0,paper)
  ui.card(left,h/2-252,width,504)
  text("My week",left+111,h/2-181,34,ink,750)
  rect(w-left-226,h/2-206,184,50,25,ui.dark and 0x10392d or 0xe0f6f1)
  text(count.." of 21 done",w-left-134,h/2-181,18,colors[1],660)
  for d=1,7 do
    local x=position(w,h,1,d)
    text(days[d],x,h/2-116,17,muted,650)
  end
  for r=1,3 do
    local _,y=position(w,h,r,1)
    text(habits[r],left+88,y,22,ink,620)
    for d=1,7 do
      local x=position(w,h,r,d)
      local on=checked(r,d)
      circle(x,y,25,on and colors[r] or ui.background)
      if on then
        line(x-10,y,x-3,y+7,4,ui.dark and ui.background or 0xffffff)
        line(x-3,y+7,x+11,y-8,4,ui.dark and ui.background or 0xffffff)
      end
    end
  end
  text(count==21 and "A full week!" or "Tap a day to mark it complete. Tap again to undo.",w/2,h/2+208,17,muted,500)
end

function tap(x,y,w,h)
  for r=1,3 do
    for d=1,7 do
      local cx,cy=position(w,h,r,d)
      if (x-cx)^2+(y-cy)^2<=28^2 then
        local i=(r-1)*7+d
        marks=marks:sub(1,i-1)..(checked(r,d) and "0" or "1")..marks:sub(i+1)
        save(marks)
        return
      end
    end
  end
end

function test()
  for _,s in ipairs({{1024,670},{768,926}}) do
    local w,h=s[1],s[2]
    tap(20,20,w,h)
    assert(marks==string.rep("0",21))
    for pass=1,2 do
      for r=1,3 do
        for d=1,7 do
          local x,y=position(w,h,r,d)
          tap(x,y,w,h)
          assert(checked(r,d)==(pass==1))
        end
      end
    end
    assert(marks==string.rep("0",21))
  end
end
