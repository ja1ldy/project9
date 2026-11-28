/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "netclient.h"
#include <arpa/inet.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <poll.h>

#define FTP_LINE 1024
#define FTP_TIMEOUT 15000

static int timedread(int fd, char *buf, int n)
{
  for (;;) {
    struct pollfd p = {fd, POLLIN, 0};
    int r = poll(&p, 1, FTP_TIMEOUT);
    if (!r) { errno = ETIMEDOUT; return -1; }
    if (r < 0) { if (errno == EINTR) continue; return -1; }
    r = read(fd, buf, n);
    if (r < 0 && errno == EINTR) continue;
    return r;
  }
}

static int line(int fd, char *buf)
{
  for (int i = 0; i < FTP_LINE - 1; i++) {
    char c;
    if (timedread(fd, &c, 1) != 1) return -1;
    if (c == '\n') {
      if (!i || buf[i - 1] != '\r') return -1;
      buf[i - 1] = 0;
      return 0;
    }
    if (!c) return -1;
    buf[i] = c;
  }
  return -1;
}

static int digit(char c) { return c >= '0' && c <= '9'; }
static int code(const char *s)
{
  if (strlen(s) < 4 || !digit(s[0]) || !digit(s[1]) || !digit(s[2])) return -1;
  return (s[0] - '0') * 100 + (s[1] - '0') * 10 + s[2] - '0';
}

static int reply(int fd, char *buf)
{
  if (line(fd, buf) < 0) return -1;
  int n = code(buf);
  if (n < 100 || n > 599) return -1;
  if (buf[3] == ' ') return n;
  if (buf[3] != '-') return -1;
  for (int i = 0; i < 128; i++) {
    if (line(fd, buf) < 0) return -1;
    if (code(buf) == n && buf[3] == ' ') return n;
  }
  return -1;
}

static int command(int fd, char *buf, const char *verb, const char *arg)
{
  char request[FTP_LINE];
  int n = snprintf(request, sizeof request, "%s%s%s\r\n", verb, arg ? " " : "", arg ? arg : "");
  if (n < 0 || n >= (int)sizeof request || writeall(fd, request, n) < 0) return -1;
  return reply(fd, buf);
}

static int number(const char **p, unsigned int max)
{
  unsigned int n = 0;
  if (!digit(**p)) return -1;
  do {
    unsigned int d = *(*p)++ - '0';
    if (n > max / 10 || (n == max / 10 && d > max % 10)) return -1;
    n = n * 10 + d;
  } while (digit(**p));
  return n;
}

static int passive(int fd, char *buf)
{
  int r = command(fd, buf, "EPSV", 0);
  const char *p;
  if (r == 229) {
    p = strchr(buf, '(');
    if (!p || strlen(++p) < 5 || p[0] < 33 || p[0] > 126 || p[0] != p[1] || p[0] != p[2]) return -1;
    char delimiter = *p;
    p += 3;
    int port = number(&p, 65535);
    return port > 0 && *p == delimiter && p[1] == ')' ? port : -1;
  }
  if (r != 500 && r != 501 && r != 502 && r != 504 && r != 522) return -1;
  if (command(fd, buf, "PASV", 0) != 227) return -1;
  p = strchr(buf, '(');
  if (!p) return -1;
  p++;
  int v[6];
  for (int i = 0; i < 6; i++) {
    v[i] = number(&p, 255);
    if (v[i] < 0 || *p++ != (i == 5 ? ')' : ',')) return -1;
  }
  // use the control peer rather than the advertised address
  return v[4] * 256 + v[5] ? v[4] * 256 + v[5] : -1;
}

static int controlconnect(const char *host, const char *port, char *peer)
{
  struct addrinfo hint = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *list;
  int e = getaddrinfo(host, port, &hint, &list);
  if (e) { fprintf(stderr, "ftp: %s: %s\n", host, gai_strerror(e)); return -1; }
  int fd = -1;
  for (struct addrinfo *p = list; p; p = p->ai_next) {
    struct sockaddr_in *a = (struct sockaddr_in *)p->ai_addr;
    if (!inet_ntop(AF_INET, &a->sin_addr, peer, 16)) continue;
    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) break;
    if (!connect(fd, p->ai_addr, p->ai_addrlen)) break;
    int saved = errno;
    close(fd); errno = saved; fd = -1;
  }
  freeaddrinfo(list);
  if (fd < 0) perror("ftp: connect");
  return fd;
}

static int usage(void)
{
  fprintf(stderr, "usage: ftp [-p port] host remote-file local-file\n       anonymous binary download only plain ftp no encryption\n");
  return 2;
}

int main(int argc, char **argv)
{
  const char *port = "21";
  if (argc > 2 && !strcmp(argv[1], "-p")) { port = argv[2]; argv += 2; argc -= 2; }
  if (argc != 4 || !*argv[1] || !*argv[2] || !*argv[3]) return usage();
  const char *p = port;
  if (number(&p, 65535) <= 0 || *p) return usage();
  for (p = argv[2]; *p; p++) if ((unsigned char)*p < 32 || (unsigned char)*p == 127) return usage();
  if (strlen(argv[2]) > FTP_LINE - 8) return usage();
  char peer[16], buf[FTP_LINE], service[6], data[4096];
  int ctl = controlconnect(argv[1], port, peer), fd = -1, out = -1, status = 1, created = 0;
  if (ctl < 0) return 1;
  int r = reply(ctl, buf);
  if (r == 120) r = reply(ctl, buf);
  if (r != 220) goto protocol;
  r = command(ctl, buf, "USER", "anonymous");
  if (r == 331) r = command(ctl, buf, "PASS", "anonymous@");
  if (r != 230 || command(ctl, buf, "TYPE", "I") != 200) goto protocol;
  r = passive(ctl, buf);
  if (r <= 0 || r > 65535) goto protocol;
  snprintf(service, sizeof service, "%u", (unsigned int)r);
  fd = netconnect(peer, service);
  if (fd < 0) goto done;
  if (!strcmp(argv[3], "-")) out = 1;
  else {
    out = open(argv[3], O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (out < 0) { perror("ftp: output"); goto done; }
    created = 1;
  }
  r = command(ctl, buf, "RETR", argv[2]);
  if (r != 125 && r != 150) goto protocol;
  while ((r = timedread(fd, data, sizeof data)) > 0) {
    if (writeall(out, data, r) < 0) { perror("ftp: write"); goto done; }
  }
  if (r < 0) { perror("ftp: data"); goto done; }
  close(fd); fd = -1;
  r = reply(ctl, buf);
  if (r != 226 && r != 250) goto protocol;
  status = 0;
  // transfer completion is independent of quit response
  if (writeall(ctl, "QUIT\r\n", 6) == 0) shutdown(ctl, SHUT_WR);
  goto done;
protocol:
  fprintf(stderr, "ftp: unexpected or malformed server response\n");
done:
  if (fd >= 0) close(fd);
  close(ctl);
  if (created) { if (close(out) < 0) status = 1; if (status) unlink(argv[3]); }
  return status;
}
