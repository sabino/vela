// A deterministic local Responses fixture for a network-isolated test VM.
// It only serves two scripted turns on loopback. It never receives any keys.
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
int main(void) {
  alarm(90);
  int srv = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in addr = {.sin_family = AF_INET,
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
                             .sin_port = htons(8123)};
  if (bind(srv, (struct sockaddr *)&addr, sizeof addr) || listen(srv, 3))
    return 2;
  for (int n = 1; n < 3; n++) {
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
    char item[2048], buf[4096];
    if (n == 1)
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
