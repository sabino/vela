// WebKit launches a second GTK process. Give the browser user a private,
// bounded Wayland listener without opening up the desktop's runtime directory.
// All relaying runs after setuid, using a small fixed set of preconnected fds.
#include <poll.h>
#include <sys/prctl.h>
#ifndef SPARES
#define SPARES 16
#endif
static int relay_once(int from, int to) {
  char data[8192];
  union {
    struct cmsghdr align;
    char b[CMSG_SPACE(64 * sizeof(int))];
  } control;
  struct iovec iov = {data, sizeof data};
  struct msghdr msg = {.msg_iov = &iov,
                       .msg_iovlen = 1,
                       .msg_control = control.b,
                       .msg_controllen = sizeof control.b};
  ssize_t n = recvmsg(from, &msg, MSG_CMSG_CLOEXEC);
  if (n <= 0)
    return -1;
  iov.iov_len = n;
  ssize_t sent =
      (msg.msg_flags & MSG_CTRUNC) ? -1 : sendmsg(to, &msg, MSG_NOSIGNAL);
  for (struct cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
    if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS) {
      int *fds = (int *)CMSG_DATA(c);
      for (size_t i = 0; i < (c->cmsg_len - CMSG_LEN(0)) / sizeof(int); i++)
        close(fds[i]);
    }
  }
  if (sent <= 0)
    return -1;
  while (sent < n) {
    ssize_t k = send(to, data + sent, n - sent, MSG_NOSIGNAL);
    if (k <= 0)
      return -1;
    sent += k;
  }
  return 0;
}
static char runtime_dir[] = "/tmp/vela-web.XXXXXX";
static struct sockaddr_un local_endpoint = {.sun_family = AF_UNIX};
static void cleanup(void) {
  unlink(local_endpoint.sun_path);
  rmdir(runtime_dir);
}
static void web_seat(int main_fd, int *spare) {
  if (!mkdtemp(runtime_dir))
    exit(2);
  int listener = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  snprintf(local_endpoint.sun_path, sizeof local_endpoint.sun_path,
           "%s/wayland-0", runtime_dir);
  if (bind(listener, (void *)&local_endpoint, sizeof local_endpoint) ||
      listen(listener, SPARES))
    exit(2);
  atexit(cleanup);
  pid_t parent = getpid(), child = fork();
  if (child < 0)
    exit(2);
  if (!child) {
    if (prctl(PR_SET_PDEATHSIG, SIGTERM) || getppid() != parent)
      _exit(1);
    close(main_fd);
    close(STDIN_FILENO);
    struct pollfd f[1 + SPARES * 2];
    f[0] = (struct pollfd){listener, POLLIN, 0};
    int count = 0;
    for (;;) {
      if (poll(f, count * 2 + 1, -1) < 0)
        _exit(0);
      for (int i = 0; i < count; i++) {
        int left = i * 2 + 1;
        for (int s = 0; s <= 1; s++) {
          if (f[left + s].revents &&
              relay_once(f[left + s].fd, f[left + 1 - s].fd) < 0) {
            close(f[left].fd);
            close(f[left + 1].fd);
            f[left].fd = f[left + 1].fd = -1;
            break;
          }
        }
      }
      if (f[0].revents & POLLIN) {
        int fd = accept(listener, NULL, NULL);
        if (fd < 0)
          _exit(1);
        f[count * 2 + 1] = (struct pollfd){fd, POLLIN, 0};
        f[count * 2 + 2] = (struct pollfd){spare[count], POLLIN, 0};
        if (++count == SPARES) {
          close(listener);
          f[0].fd = -1;
        }
      }
    }
  }
  close(listener);
  for (int k = 0; k < SPARES; k++)
    close(spare[k]);
  setenv("XDG_RUNTIME_DIR", runtime_dir, 1);
  setenv("WAYLAND_DISPLAY", "wayland-0", 1);
}
