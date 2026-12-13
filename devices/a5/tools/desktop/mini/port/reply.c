// A deterministic local Responses fixture for a network-isolated test VM.
// It serves scripted Responses events on loopback. It never receives any keys.
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>
#define START                                                                  \
  "data: {\"type\":\"response.created\",\"response\":{\"id\":\"turn%d\"}}\n\n"
#define END                                                                    \
  "data: "                                                                     \
  "{\"type\":\"response.completed\",\"response\":{\"id\":\"turn%d\","          \
  "\"usage\":{\"input_tokens\":0,\"output_tokens\":0,\"total_tokens\":0}}}"    \
  "\n\n"
int main(int argc, char **argv) {
  alarm(180);
  FILE *fixtures = argc == 2 ? fopen(argv[1], "r") : NULL;
  if (argc == 2 && !fixtures)
    return 9;
  int launch = fixtures && getenv("VELA_TEST_LAUNCH");
  int srv = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in addr = {.sin_family = AF_INET,
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
                             .sin_port = htons(8123)};
  if (bind(srv, (struct sockaddr *)&addr, sizeof addr) || listen(srv, 3))
    return 2;
  for (int n = 1; n <= (fixtures ? (launch ? 8 : 7) : 2); n++) {
    int fd = accept(srv, NULL, NULL);
    if (fd < 0)
      return 3;
    FILE *f = fdopen(fd, "r");
    char header[2048];
    long len = 0;
    while (fgets(header, sizeof header, f) && header[0] != '\r') {
      if (!strncasecmp(header, "Content-Length:", 15))
        len = atol(header + 15);
    }
    if (len <= 0 || len > 750000)
      return 4;
    char *req = calloc(1, len + 1);
    if (!req || fread(req, 1, len, f) != (size_t)len)
      return 5;
    const char *api =
        strstr(req, "\"exec_command\"") ? "exec_command" : "shell_command";
    const char *key = api[0] == 'e' ? "cmd" : "command";
    fprintf(stderr, "FIXTURE request %d, tool %s, result received %s\n", n, api,
            strstr(req, "function_call_output") ? "yes" : "no");
    const char *call =
        "data: "
        "{\"type\":\"response.output_item.done\",\"item\":{\"type\":\"function_"
        "call\",\"call_id\":\"demo\",\"name\":\"%s\",\"arguments\":\"{\\\"%"
        "s\\\":\\\"echo mini-armv7 > arm-test.txt\\\"}\"}}\n\n";
    const char *reply =
        "data: "
        "{\"type\":\"response.output_item.done\",\"item\":{\"type\":"
        "\"message\",\"role\":\"assistant\",\"id\":\"r2\",\"content\":[{"
        "\"type\":\"output_text\",\"text\":\"Fixture complete\"}]}}\n\n";
    char item[16384], buf[18000];
    if (fixtures) {
      if (n == 1 && (!strstr(req, "vela_device") || !strstr(req, "vela_app")))
        return 6;
      if (n == 2 && !strstr(req, "Installed week"))
        return 7;
      if (n == 3 && !strstr(req, "week"))
        return 8;
      if (n == 4 && !strstr(req, "Opening Calculator"))
        return 10;
      if (n == 1)
        fprintf(stderr, "Skills in request: %s\n",
                strstr(req, "vela-app-builder") && strstr(req, "vela-icon") &&
                        strstr(req, "vela-device") && strstr(req, "vela-voice")
                    ? "yes"
                    : "no");
      if (n == 5 && !strstr(req, "Change the heading"))
        return 12;
      if (n == 6 && !strstr(req, "My week"))
        return 13;
      if (n == 7 && !strstr(req, "Installed week"))
        return 14;
      if (n == 8 && !strstr(req, "Submitted launch to Vela"))
        return 15;
      if (n < 4 || n == 5 || n == 6 || (launch && n == 7)) {
        strcpy(item, "data: ");
        if (!fgets(item + 6, sizeof item - 10, fixtures))
          return 11;
        strcat(item, "\n");
      } else
        strcpy(item, reply);
    } else if (n == 1)
      snprintf(item, sizeof item, call, api, key);
    else
      strcpy(item, reply);
    int sz = snprintf(buf, sizeof buf, START "%s" END, n, item, n);
    dprintf(
        fd,
        "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nContent-Length: "
        "%d\r\nConnection: close\r\n\r\n%s",
        sz, buf);
    free(req);
    fclose(f);
  }
}
