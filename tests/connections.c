// Host, ARM emulation and tablet test. Only the process's own ephemeral
// loopback listener is used. The VM gets no display, account or workspace.
#define main touch_entry
#include "../native/touch.c"
#undef main
#include <arpa/inet.h>
#include <assert.h>
#include <sys/wait.h>

static int serve(int srv) {
  alarm(30);
  for (int i = 0; i < 5; ++i) {
    int fd = accept(srv, NULL, NULL);
    if (fd < 0)
      return 1;
    FILE *in = fdopen(fd, "r");
    char line[4096];
    if (!fgets(line, sizeof line, in))
      return 2;
    bool post = i == 1;
    if (strncmp(line, post ? "POST / HTTP/" : "GET / HTTP/", post ? 12 : 11))
      return 3;
    size_t n = 0;
    while (fgets(line, sizeof line, in) && line[0] != '\r') {
      if (!strncasecmp(line, "Content-Length:", 15))
        n = atoi(line + 15);
    }
    if (post) {
      const char *expect = "{\"light\":true}";
      if (n != strlen(expect) || fread(line, 1, n, in) != n ||
          memcmp(line, expect, n))
        return 4;
    }
    if (i == 2)
      dprintf(
          fd,
          "HTTP/1.1 302 Found\r\nLocation: /not-followed\r\nContent-Length: "
          "0\r\nConnection: close\r\n\r\n");
    else if (i == 3)
      dprintf(fd, "HTTP/1.1 200 OK\r\nContent-Length: 65537\r\nConnection: "
                  "close\r\n\r\n");
    else if (i == 4)
      dprintf(fd,
              "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: "
              "close\r\n\r\n%c%c",
              255, 255);
    else {
      usleep(40000);
      const char reply[] = "{\"ok\":true,\"v\":[-7,null,3.5],\"s\":\"Café\"}";
      dprintf(fd,
              "HTTP/1.1 200 OK\r\nContent-Type: "
              "application/json\r\nContent-Length: %zu\r\nConnection: "
              "close\r\n\r\n%s",
              sizeof reply - 1, reply);
    }
    fclose(in);
  }
  return 0;
}
static void evaluate(const char *text) {
  assert(!luaL_loadstring(vm, text));
  call(0);
}
static void synthetic_input(GdkEventType phase, int sequence) {
  GdkEventTouch e = {.type = phase,
                     .sequence = (GdkEventSequence *)(uintptr_t)sequence,
                     .x = sequence * 3,
                     .y = 129};
  assert(dispatch_touch(&e, 768, 926));
  assert(!in_tap);
}
static void contacts_check(void) {
  strcpy(source, "title='Tap test'\nn=0\nfunction tap(x,y,w,h) assert(w==768 "
                 "and y==129) n=n+1 end\n");
  prepare(strlen(source));
  synthetic_input(GDK_TOUCH_BEGIN, 31);
  synthetic_input(GDK_TOUCH_END, 31);
  synthetic_input(GDK_TOUCH_BEGIN, 37);
  synthetic_input(GDK_TOUCH_BEGIN, 52);
  synthetic_input(GDK_TOUCH_END, 52);
  synthetic_input(GDK_TOUCH_END, 37);
  evaluate("assert(n==1)");
  lua_close(vm);
  strcpy(source, "title='Contact test'\nn=0 f={}\n"
                 "function touch(phase,id,x,y,w,h)\n"
                 "assert(id>=1 and id<=10 and w==768 and y==129)\n"
                 "if phase=='begin' then assert(not f[id]) f[id]=x n=n+1\n"
                 "elseif phase=='end' or phase=='cancel' then assert(f[id]) "
                 "f[id]=nil n=n-1\n"
                 "else assert(phase=='move' and not "
                 "net.get('http://127.0.0.1/')) end end\n");
  prepare(strlen(source));
  for (int i = 0; i < 11; i++)
    synthetic_input(GDK_TOUCH_BEGIN, 91 + 5 * i);
  evaluate("assert(n==10 and f[1]==273)");
  synthetic_input(GDK_TOUCH_END, 96);
  synthetic_input(GDK_TOUCH_BEGIN, 205);
  synthetic_input(GDK_TOUCH_UPDATE, 205);
  evaluate("assert(n==10 and f[2]==615)");
  synthetic_input(GDK_TOUCH_CANCEL, 91);
  evaluate("assert(n==0 and next(f)==nil)");
  assert(!fingers.count && !fingers.multiple);
  lua_close(vm);
  puts("PASS 10 Lua contacts, slot reuse, cancel, legacy single release");
}
int main(int argc, char **argv) {
  assert(geteuid() != 0);
  signal(SIGPIPE, SIG_IGN);
  alarm(45);
  contacts_check();
  int srv = socket(AF_INET, SOCK_STREAM, 0);
  assert(srv >= 0);
  struct sockaddr_in addr = {.sin_family = AF_INET,
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  socklen_t n = sizeof addr;
  assert(!bind(srv, (void *)&addr, n) && !listen(srv, 4) &&
         !getsockname(srv, (void *)&addr, &n));
  pid_t pid = fork();
  assert(pid >= 0);
  if (!pid)
    _exit(serve(srv));
  close(srv);
  snprintf(source, sizeof source,
           "title='Local check'\nurl='http://127.0.0.1:%d/'\n"
           "function tap(i)\n"
           " assert(not net.get('file:///invalid'))\n"
           " assert(not net.get('http://user@127.0.0.1/'))\n"
           " if i==1 then "
           "assert(net.post(url,assert(json.encode({light=true})),'write'))\n"
           " else assert(net.get(url,'read')) end\n"
           " assert(not net.get(url))\nend\n"
           "function response(tag,status,body,err)\n"
           " assert(not net.get(url))\n"
           " result={tag=tag,status=status,text=body,err=err}\nend\n",
           ntohs(addr.sin_port));
  prepare(strlen(source));
  evaluate("assert(not device.status().live and not net.get(url))\n"
           "assert(not json.decode('{') and not json.decode('null trailing'))\n"
           "assert(json.decode('null')==json.null and "
           "json.encode(json.null)=='null')\n"
           "local x={} x.self=x assert(not json.encode(x))\n"
           "assert(not json.encode({[1]='a',b=5}) and not json.encode(0/0))\n"
           "assert(not json.encode(string.rep('a',65537)))");
  evaluate(
      "assert(json.encode(json.decode('[]'))=='[]' and json.encode({})=='{}') "
      "assert(json.encode(json.array())=='[]')");
  running = true;
  evaluate("assert(device.status().live and not net.get(url))");
  if (argc == 2 && !strcmp(argv[1], "tablet"))
    evaluate("local s=device.status() assert(s.battery and s.battery>=0 and "
             "s.battery<=100 and s.power and s.brightness and s.wifi~=nil and "
             "s.temperature and s.freeMiB>0)");
  for (int i = 0; i < 5; ++i) {
    lua_getglobal(vm, "tap");
    lua_pushinteger(vm, i);
    in_tap = true;
    call(1);
    in_tap = false;
    assert(net_busy);
    while (net_busy)
      g_main_context_iteration(NULL, TRUE);
    if (i < 2) {
      evaluate(i ? "assert(result.tag=='write')"
                 : "assert(result.tag=='read')");
      evaluate("assert(result.status==200 and not result.err)\n"
               "local obj=assert(json.decode(result.text))\n"
               "local v=assert(json.decode(assert(json.encode(obj))))\n"
               "assert(v.ok and v.v[1]==-7 and v.v[2]==json.null and "
               "v.v[3]==3.5 and v.s=='Café')");
    } else if (i == 2)
      evaluate("assert(result.status==302)");
    else
      evaluate("assert(result.status==0 and result.err and result.text=='')");
  }
  int status;
  assert(waitpid(pid, &status, 0) == pid && status == 0);
  char temp[] = "./state-XXXXXX";
  assert(mkdtemp(temp));
  snprintf(statefile, sizeof statefile, "%s/state", temp);
  evaluate("for i=1,100 do save(tostring(i)) end");
  assert(checkpoint.next && !strcmp(checkpoint.next, "100") &&
         checkpoint.timer);
  assert(flush_state(NULL) == G_SOURCE_CONTINUE);
  evaluate("save('final')");
  running = false;
  g_source_remove(checkpoint.timer);
  assert(flush_state(NULL) == G_SOURCE_REMOVE);
  char saved[32] = {0};
  assert(read_regular(statefile, saved, sizeof saved) == 5 &&
         !strcmp(saved, "final"));
  assert(!unlink(statefile) && !rmdir(temp));
  lua_close(vm);
  puts("PASS live device status, tap-only HTTP GET/POST, JSON, no redirects, "
       "size and UTF-8 bounds");
  return 0;
}
