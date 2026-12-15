-- A reusable collection and two selectable views, with no gesture handlers.
title = "Field Notes"
local dark = ui.dark
local accent = dark and 0x83daca or 0x006758
local ink = dark and 0xf0f2f4 or 0x172828
local muted = dark and 0xa8b5b7 or 0x657275
local paper = dark and 0x161c1e or 0xf4f6f5
local sheet = dark and 0x20282a or 0xffffff
local selected = 1
local notebook = state
local places = {
  {"Ilha do Mel","Paraná","At low tide the sand between the two hills turns to glass. I followed the tracks of a tiny crab until they disappeared under the next wave."},
  {"São Francisco","Santa Catarina","By the old harbour the fishing boats turn in their reflections. A single bright blue rope runs from the nearest bow to the jetty."},
  {"Itapoá","Santa Catarina","The first clear morning in a week. Two white herons are standing where fresh water slips between the dunes."},
  {"Guaraqueçaba","Paraná","From the pier the forest seems to climb straight out of the sea. The only sound is a wooden hull tapping the steps."},
  {"Matinhos","Paraná","The tide is coming in across the rocks. There is just enough room on the dry sand for a bicycle and a line of small footprints."},
  {"Guaratuba","Paraná","A ferry leaves a long silver crease in the bay. Behind it the hills turn a little bluer with every passing cloud."},
  {"Laguna","Santa Catarina","The lighthouse blinks over the dunes. Down in the channel the water is almost black, except for one moving patch of pale green."},
  {"Garopaba","Santa Catarina","Gulls follow the fishing fleet home. A small café has put the chairs out early, still wet from the rain."},
  {"Bombinhas","Santa Catarina","A trail behind the village leads to a cove. A broken shell lies on the path, full of clean rainwater."},
  {"Ubatuba","São Paulo","One last shower shook the palms. Then the sky cleared all at once and every leaf on the hill caught the light."},
  {"Ilhabela","São Paulo","Sailboats came around the headland in pairs, close enough to hear the lines strike their masts."},
  {"Paraty","Rio de Janeiro","The tide came up the cobbled street. The reflection of a yellow door floated beneath a row of windows."},
  {"Ilha Grande","Rio de Janeiro","From the forest path I could hear the sea long before I could see it. Only a line of white foam showed through the trees."},
  {"Cabo Frio","Rio de Janeiro","A cool wind has drawn stripes in the water. The blue on the far side of the channel is almost too bright to look at."},
  {"Arraial do Cabo","Rio de Janeiro","The boats are quiet this morning. A rounded stone at the waterline changes from chalk white to deep grey with every wave."},
  {"Trancoso","Bahia","The grass is damp under the big trees. Beyond the little white church, a strip of blue appears between the branches."},
  {"Itacaré","Bahia","A band of dark rock divides the river from the sea. The water on one side is brown, the water on the other green."},
  {"Salvador","Bahia","The last ferry crosses the bay as the lamps come on. From the upper town it looks like a match moving across the water."}
}
local function drawPlace(i,x,y,w,h)
  local place = places[i]
  local active = selected==i
  if active then rect(x+4,y+2,w-12,h-4,19,dark and 0x23433f or 0xd9eee8) end
  local tone = ({0x2d9682,0x5e8ebe,0xc77851,0x8a7cba})[(i-1)%4+1]
  circle(x+31,y+h/2,17,tone)
  text(string.format("%02d",i),x+31,y+h/2,13,0xffffff,640)
  text(place[1],x+60,y+h/2-11,17,active and accent or ink,640,"left",w-74)
  text(place[2],x+60,y+h/2+12,14,muted,460,"left",w-74)
end
local function choose(i)
  assert(places[i])
  selected=i
end
local function coast(x,y,w,h,i)
  local sky=dark and 0x253c53 or 0xfcd4a2
  local sun=dark and 0xfde2ba or 0xfff5d7
  local sea=dark and 0x275968 or 0x469f9f
  rect(x,y,w,h,26,sky)
  local cx=x+w*(.70+.045*math.sin(i))
  circle(cx,y+h*.4,h*.23,sun)
  rect(x,y+h*.55,w,h*.45,23,sea)
  rect(x,y+h*.55,w,h*.2,0,sea)
  for k=0,9 do
    local span=12+29*math.abs(math.cos(k*1.4))
    local dx=cx+math.sin(k*2.1)*10
    line(dx-span,y+h*.58+k*4,dx+span,y+h*.58+k*4,2,dark and 0xc9b69a or 0xf9d6ae)
  end
  local ridge={x,y+h*.67,x,y+h*.36,x+w*.06,y+h*.33,x+w*.13,y+h*.36,
               x+w*.19,y+h*.32,x+w*.26,y+h*.39,x+w*.29,y+h*.38,
               x+w*.37,y+h*.49,x+w*.40,y+h*.48,x+w*.54,y+h*.59,x+w*.52,y+h*.62}
  polygon(ridge,dark and 0x142c39 or 0x517c74)
  polygon({x,y+h*.76,x,y+h*.42,x+w*.07,y+h*.45,x+w*.16,y+h*.54,
           x+w*.21,y+h*.53,x+w*.31,y+h*.66,x+w*.43,y+h*.715,
           x+w*.39,y+h*.73,x+w*.22,y+h*.71,x+w*.08,y+h*.76},
            dark and 0x10272c or 0x195958)
  for k=0,2 do
    local px,py=x+w*.51+k*18,y+21+(k%2)*9
    local color=dark and 0x92b5c8 or 0x254346
    line(px-5,py,px,py+3,1.6,color)
    line(px,py+3,px+5,py-1,1.6,color)
  end
end
function icon()
  rect(0,0,80,80,0,dark and 0x153731 or 0x007968)
  rect(15,11,50,58,10,0xfff3d7)
  rect(21,11,4,58,1,0xffcf88)
  circle(44,31,9,0xec9458)
  rect(30,44,26,4,2,0x167763)
  rect(30,53,20,4,2,0x167763)
end
function draw(w,h)
  local side=math.min(320,math.floor(w*.355))
  local x=side+31
  local width=w-x-27
  local hero=math.min(202,math.floor(h*.235))
  local p=places[selected]
  rect(0,0,w,h,0,paper)
  if h<548 then
    text("My notebook",27,39,25,ink,650,"left")
    ui.textView {id="journal",x=23,y=74,width=w-46,height=h-96,
      text=notebook,fontSize=19,background=sheet,color=ink,accent=accent,
      didChange=function(value) notebook=value;save(value) end}
    return
  end
  rect(11,11,side-7,h-22,28,sheet)
  text(title,32,53,29,ink,700,"left",side-48)
  text(#places.." entries",33,87,16,muted,500,"left")
  ui.list {id="coast",x=17,y=114,width=side-21,height=h-146,
    count=#places,rowHeight=72,revision=selected,background=sheet,
    displayCell=drawPlace,didSelect=choose}
  text(p[2],x+2,40,16,accent,620,"left")
  text(p[1],x,81,33,ink,710,"left",width)
  coast(x,114,width,hero,selected)
  local top=hero+133
  local body=math.min(220,math.floor((h-top-74)*.54))
  ui.textView {id="entry",x=x,y=top,width=width,height=body,
    fontSize=20,color=ink,background=paper,accent=accent,text=p[3]}
  text("My notebook",x+4,top+body+29,20,ink,650,"left")
  local y=top+body+53
  ui.textView {id="journal",x=x,y=y,width=width,height=h-y-27,
    text=notebook,fontSize=19,background=sheet,color=ink,accent=accent,
    didChange=function(value) notebook=value;save(value) end}
  if #notebook==0 then text("Write a note…",x+19,y+25,18,muted,450,"left") end
end
function tap() end
function test()
  local previous=selected
  choose(#places)
  assert(selected==18 and places[selected][1]=="Salvador")
  choose(previous)
  assert(type(ui.textView)=="function" and type(ui.list)=="function")
end
