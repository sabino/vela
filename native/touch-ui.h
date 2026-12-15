// A small semantic palette and controls composed from the existing sandboxed
// drawing primitives. They use the same per-callback drawing and VM budgets.
static void register_controls(void) {
  static const char source[] =
      "local r, c, t, l = rect, circle, text, line\n"
      "local d = ui.dark\n"
      "ui.background = d and 0x000000 or 0xf2f2f7\n"
      "ui.surface = d and 0x1c1c1e or 0xffffff\n"
      "ui.label = d and 0xf9f9fb or 0x171719\n"
      "ui.secondary = d and 0xb4b4bb or 0x68686e\n"
      "ui.separator = d and 0x39393c or 0xd8d8dd\n"
      "ui.accent = d and 0x67adff or 0x006eed\n"
      "ui.green = d and 0x30d158 or 0x28b754\n"
      "ui.red = d and 0xff6961 or 0xe32b34\n"
      "function ui.card(x,y,w,h) r(x,y,w,h,math.min(24,h/3),ui.surface) end\n"
      "function ui.button(label,x,y,w,h,filled)\n"
      "  assert(w>=44 and h>=44, 'Use a 44px or larger button')\n"
      "  r(x,y,w,h,h/2,filled and 0x007aff or ui.surface)\n"
      "  t(label,x+w/2,y+h/2,18,filled and 0xffffff or ui.accent,610)\n"
      "end\n"
      "function ui.switch(cx,cy,on)\n"
      "  r(cx-26,cy-16,52,32,16,on and ui.green or ui.separator)\n"
      "  c(cx+(on and 10 or -10),cy,13.5,0xffffff)\n"
      "end\n"
      "function ui.check(cx,cy,on,color)\n"
      "  c(cx,cy,16,on and (color or ui.accent) or ui.separator)\n"
      "  if on then "
      "l(cx-7,cy,cx-2,cy+5,3,0xffffff);l(cx-2,cy+5,cx+8,cy-6,3,0xffffff)\n"
      "  else c(cx,cy,14,ui.surface) end\n"
      "end\n"
      "function ui.segment(labels,selected,x,y,w,h)\n"
      "  assert(#labels>0 and #labels<=8 and h>=44 and w>=44*#labels, 'Invalid "
      "segment layout')\n"
      "  r(x,y,w,h,h/2,ui.separator);local dx=w/#labels\n"
      "  for i,label in ipairs(labels) do\n"
      "    if i==selected then r(x+(i-1)*dx+3,y+3,dx-6,h-6,h/2,ui.surface) "
      "end\n"
      "    t(label,x+(i-.5)*dx,y+h/2,16,ui.label,i==selected and 650 or 500)\n"
      "  end\n"
      "end";
  lua_newtable(vm);
  lua_pushboolean(vm, night);
  lua_setfield(vm, -2, "dark");
  lua_pushboolean(vm,reduced_motion);
  lua_setfield(vm,-2,"reduceMotion");
  lua_setglobal(vm, "ui");
  if (luaL_loadbufferx(vm, source, sizeof source - 1, "ui", "t"))
    fail("Invalid control library");
  call(0);
}
