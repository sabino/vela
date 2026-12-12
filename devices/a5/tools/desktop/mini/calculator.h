static struct calculator {
  char entry[40], history[4][112];
  double a;
  int op;
  bool newnum, err;
} calc = {.entry = "0"};
static const char *labels[] = {"AC", "±", "%", "÷", "7", "8", "9",
                               "×",  "4", "5", "6", "−", "1", "2",
                               "3",  "+", "0", ".", "="};
static void result(double z) {
  calc.err = !isfinite(z);
  if (calc.err) {
    strcpy(calc.entry, "Error");
    calc.op = 0;
  } else
    g_ascii_formatd(calc.entry, sizeof calc.entry, "%.12g", z == 0 ? 0 : z);
  calc.newnum = true;
}
static void digit(int i) {
  if (i < 0 || i >= COUNT(labels))
    return;
  if (!i || calc.err) {
    memset(calc.entry, 0, sizeof calc.entry);
    calc.a = 0;
    calc.op = 0;
    calc.err = false;
    calc.newnum = false;
    strcpy(calc.entry, "0");
    if (!i)
      return;
  }
  char *s = calc.entry;
  double z = g_ascii_strtod(s, NULL);
  if (i == 1) {
    if (!strchr(s, 'e') && strlen(s) < 31) {
      if (s[0] == '-')
        memmove(s, s + 1, strlen(s));
      else {
        memmove(s + 1, s, strlen(s) + 1);
        s[0] = '-';
      }
    } else
      result(-z);
  } else if (i == 2) {
    result(calc.op == 11 || calc.op == 15 ? calc.a * z / 100 : z / 100);
    calc.newnum = false;
  } else if (i == 3 || i == 7 || i == 11 || i == 15 || i == 18) {
    if (calc.op && !calc.newnum) {
      double a = calc.a;
      switch (calc.op) {
      case 3:
        result(z == 0 ? NAN : a / z);
        break;
      case 7:
        result(a * z);
        break;
      case 11:
        result(a - z);
        break;
      case 15:
        result(a + z);
        break;
      }
      if (calc.err)
        return;
      memmove(calc.history[1], calc.history[0], sizeof(calc.history[0]) * 3);
      snprintf(calc.history[0], 112, "%.9g %s %.9g = %s", a, labels[calc.op], z,
               s);
    }
    calc.a = g_ascii_strtod(s, NULL);
    calc.op = i == 18 ? 0 : i;
    calc.newnum = true;
  } else {
    if (calc.newnum) {
      strcpy(s, "0");
      calc.newnum = false;
    }
    if (i == 17 && strchr(s, '.'))
      return;
    if (i != 17 && !strcmp(s, "0"))
      *s = 0;
    if (strlen(s) < 13)
      g_strlcat(s, labels[i], sizeof calc.entry);
  }
}
static void calculator(void) {
  header("Calculator", 0x08090e, WHITE);
  int w = MIN(W - 58, 638), x = (W - w) / 2, top = CLAMP(H * .298, 166, 330),
      step = MIN(112, (H - top - 35) / 5), dx = w / 4;
  txt(x + 5, top - 103, 16, 510, 0xb4bac9, L, w - 85,
      calc.op ? fmt("%.10g %s", calc.a, labels[calc.op]) : calc.history[0]);
  txt(x + w - 10, top - 52, strlen(calc.entry) > 10 ? 51 : 70, 415, WHITE, R,
      w - 16, calc.entry);
  if (W > 950 && calc.history[0][0]) {
    txt(21, top + 8, 17, 640, 0xb7bbc7, L, x - 26, "Recent");
    for (int j = 0; j < 4; j++)
      txt(21, top + 53 + 40 * j, 14, 500, 0x9098ac, L, x - 31, calc.history[j]);
  }
  for (int i = 0; i < 19; i++) {
    int k = i + (i > 16), xx = x + k % 4 * dx + 5, yy = top + k / 4 * step,
        ww = (i == 16 ? 2 : 1) * dx - 10;
    bool op = (k % 4 == 3), sel = op && calc.op == i;
    box(xx, yy, ww, step - 10, (step - 10) / 2.,
        sel     ? WHITE
        : op    ? 0xff970b
        : i < 3 ? 0xabb0bb
                : 0x2a2c35,
        1);
    txt(xx + ww / 2, yy + (step - 10) / 2., i ? 35 : 27, 500,
        sel     ? 0xe78300
        : i < 3 ? INK
                : WHITE,
        C, ww, labels[i]);
    hit(KEY + i, xx, yy, ww, step - 10);
  }
}
