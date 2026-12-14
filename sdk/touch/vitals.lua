-- A device dashboard with an opt-in, read-only Vela release check.
-- Only a tap on Check for Updates connects. No readings are sent.
title = "Vitals"
local latest = "Check for Updates"
local pending = false
local info
local green = ui.dark and 0x52dda1 or 0x118456
local blue = ui.dark and 0x85bfff or 0x1763bc
local function read()
  local data = device.status()
  if data.live then return data end
  -- Stable sample values for the two offline preview sizes.
  return {battery=84, power="Charging", brightness=62, wifi=true,
          temperature=34.5, freeMiB=1468}
end
info=read()

function icon()
  rect(0,0,80,80,0,ui.dark and 0x16271f or 0x24be83)
  for i=1,5 do
    local h=({12,28,52,32,16})[i]
    rect(9+i*10-3,40-h/2,7,h,3.5,ui.dark and 0x6bf4aa or 0xf3fff9)
  end
end

local function dims(w,h)
  local width=math.min(w-80,704)
  return (w-width)/2,h/2-259,width
end
local function metric(mid,y,name,value,color)
  text(name,mid,y,16,ui.secondary,500)
  text(value,mid,y+35,24,color,650)
end
local function percent(n)
  return n and string.format("%.0f%%",n) or "—"
end
function draw(w,h)
  local x,y,W=dims(w,h)
  rect(0,0,w,h,0,ui.background)
  text("This iPad",x+76,y+23,32,ui.label,730)
  ui.button("Refresh",x+W-124,y,124,48,false)
  ui.card(x,y+75,W,185)
  local fill=math.min(1,math.max(0,(info.battery or 0)/100))
  local tint=fill<.2 and ui.red or green
  text("Battery",x+82,y+118,20,ui.label,620)
  text(percent(info.battery),x+W-84,y+118,31,tint,710)
  for i=0,39 do
    local step=(W-84)/40
    rect(x+44+step*i,y+157,step-4,35,5,i<math.floor(fill*40+.5) and tint or ui.separator)
  end
  text(info.power or "Unavailable",w/2,y+225,16,ui.secondary,510)
  ui.card(x,y+278,W,122)
  local wifi="—"
  if info.wifi~=nil then wifi=info.wifi and "Linked" or "Offline" end
  metric(x+W*.125,y+320,"Wi-Fi",wifi,blue)
  metric(x+W*.375,y+320,"Brightness",percent(info.brightness),ui.label)
  metric(x+W*.625,y+320,"Sensor",info.temperature and string.format("%.1f °C",info.temperature) or "—",ui.label)
  metric(x+W*.875,y+320,"Free space",info.freeMiB and string.format("%.1f GiB",info.freeMiB/1024) or "—",ui.label)
  ui.button(latest,x,y+430,W,57,true)
  text(info.live and "Checks sabino.pro for Vela releases. Device readings stay here." or
       "Preview with sample readings",w/2,y+519,15,ui.secondary,460)
end
function tap(tx,ty,w,h)
  local x,y,W=dims(w,h)
  if tx>=x+W-124 and tx<=x+W and ty>=y and ty<=y+48 then info=read() end
  if tx>=x and tx<=x+W and ty>=y+430 and ty<=y+487 and not pending then
    pending=net.get("https://sabino.pro/vela/version.json","version")
    latest=pending and "Checking…" or "Try Again"
  end
end
function response(tag,status,body,err)
  if tag~="version" then return end
  pending=false
  local v=status==200 and json.decode(body)
  local ver=type(v)=="table" and v.version
  if type(ver)=="string" and #ver<17 and ver:match("^%d+%.%d+%.%d+$") then
    latest="Latest release   ·   Vela "..ver
  else latest="Couldn’t check   ·   Try Again" end
end
function test()
  assert(not device.status().live)
  assert(not net.get("https://example.org"))
  response("version",200,'{"version":"1.3.0"}')
  assert(latest:find("1.3.0",1,true))
  response("version",503,"")
  assert(latest:find("Try Again",1,true))
  response("version",200,'{"version":1}')
  assert(latest:find("Try Again",1,true))
  latest="Check for Updates"
end
