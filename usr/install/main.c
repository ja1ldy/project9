/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include <curses.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include "../../include/diskctl.h"
#include "../../include/p9newfs.h"
#include "../../include/p9hostname.h"
#include "../../include/account.h"
#include "../../include/mode.h"

extern int account(int, const char *, const char *, const char *);

extern int diskctl(int, int, int, int, void *);

static int active;
static SCREEN *terminal;
static struct diskinfo disks[DC_MAX];
static int ids[DC_MAX], count;

static void
leave_screen(void)
{
  if(active){
    endwin();
    active = 0;
    delscreen(terminal);
    terminal = 0;
    fputs("\033[0m\033[2J\033[H", stdout);
    fflush(stdout);
  }
}

static int
screen(void)
{
  struct termios mode;
  const char *type = getenv("TERM");

  if(!type || !*type)
    type = "project9";
  use_env(FALSE);
  use_tioctl(TRUE);
  terminal = newterm(type, stdout, stdin);
  if(!terminal){
    fprintf(stderr, "install: cannot initialize terminal type '%s' (check terminfo)\n", type);
    return -1;
  }
  active = 1;
  if(LINES < 18 || COLS < 60){
    leave_screen();
    fprintf(stderr, "install: terminal must be at least 60 by 18\n");
    return -1;
  }
  if(cbreak()==ERR || noecho()==ERR || keypad(stdscr, 1)==ERR || tcgetattr(0,&mode)<0){leave_screen();return -1;}
  mode.c_lflag &= ~(ISIG | IEXTEN);
  mode.c_iflag &= ~IXON;
  if(tcsetattr(0, TCSANOW, &mode) < 0){
    leave_screen();
    return -1;
  }
  clear();
  return 0;
}

static void
line(int y, const char *s)
{
  move(y, 2);
  addnstr(s, COLS-4);
}

static void
header(const char *s)
{
  clear();
  move(0, 2);
  standout();
  addstr(" Project9 installation ");
  standend();
  line(2, s);
  for(int i = 2; i < COLS-2; i++){
    mvaddch(1, i, '-');
    mvaddch(LINES-5, i, '-');
  }
  line(LINES-1, " Project9 sysinstall   Esc cancel before confirmation");
}

static int
inputline(char *s,int max)
{
  int n=0,y,x,overflow=0;
  getyx(stdscr,y,x);
  if(max>COLS-x-1)max=COLS-x-1;
  if(max<0)return ERR;
  s[0]=0;
  for(;;){
    refresh();
    int c=getch();
    if(c==ERR || c==3 || c==4 || c==27)return ERR;
    if(c=='\n' || c=='\r' || c==KEY_ENTER)return overflow?ERR:OK;
    if(c==KEY_BACKSPACE || c==8 || c==127){
      if(overflow){overflow--;continue;}
      if(n){s[--n]=0;mvaddch(y,x+n,' ');move(y,x+n);}
    } else if(c>=32 && c<127){
      if(n==max){if(overflow<1000000)overflow++;beep();continue;}
      s[n++]=c;s[n]=0;addch(c);
    }
  }
}

static char rootpass[ACCOUNT_PASSWORD], userpass[ACCOUNT_PASSWORD];
static char username[ACCOUNT_NAME], primary[6];
static int administrator;

static void
wipe_passwords(void)
{
  volatile char *p = rootpass;
  for(size_t i = 0; i < sizeof(rootpass); i++) p[i] = 0;
  p = userpass;
  for(size_t i = 0; i < sizeof(userpass); i++) p[i] = 0;
}

static int
secret(char *password)
{
  int n = 0, overflow = 0;
  refresh();
  for(;;){
    int c = getch();
    if(c == ERR || c == 3 || c == 4 || c == 27) return -1;
    if(c == '\n' || c == '\r' || c == KEY_ENTER){
      password[n] = 0;
      return overflow ? -1 : n;
    }
    if(c == KEY_BACKSPACE || c == 8 || c == 127){
      if(overflow) overflow--;
      else if(n) password[--n] = 0;
    } else if(c >= 32 && c < 127){
      if(n < ACCOUNT_PASSWORD-1) password[n++] = c;
      else if(overflow < 1000000) overflow++;
    }
  }
}

static int
password_pair(const char *label, char *password)
{
  char again[ACCOUNT_PASSWORD] = {0};
  header(label);
  line(4, "Password (12 to 96 characters, input hidden): ");
  int n = secret(password);
  if(n < 0) return -1;
  line(6, "Retype password: ");
  int m = secret(again);
  int ok = n >= ACCOUNT_MIN_PASSWORD && n == m && !strcmp(password, again);
  volatile char *p = again;
  for(size_t i = 0; i < sizeof(again); i++) p[i] = 0;
  if(!ok){
    line(8, "Passwords do not match or are too short");
    refresh();
    return -1;
  }
  return 0;
}

static int
accounts(void)
{
  char answer[8];
  for(;;){
    header("5. Account configuration");
    line(4, "p: set root password and optionally create a local user");
    line(5, "n: defer account setup to first boot (default)");
    line(7, "accounts: ");
    if(inputline(answer, sizeof(answer)-1) == ERR) return -1;
    if(!answer[0] || !strcmp(answer, "n")) return 0;
    if(!strcmp(answer, "p")) break;
  }
  if(password_pair("Set the installed root password", rootpass) < 0) return -1;
  header("Create a local user");
  line(4, "Leave the user name empty for a root-only installation");
  line(6, "user: ");
  if(inputline(username, sizeof(username)-1) == ERR) return -1;
  if(!username[0]) return 0;
  if(!strcmp(username, "root") || username[0] < 'a' || username[0] > 'z') return -1;
  for(const char *s = username; *s; s++)
    if(!(*s >= 'a' && *s <= 'z') && !(*s >= '0' && *s <= '9') && *s != '_' && *s != '-') return -1;
  line(8, "Primary numeric group (empty uses the new user ID): ");
  if(inputline(primary, sizeof(primary)-1) == ERR) return -1;
  if(primary[0]){
    unsigned long gid = 0;
    for(const char *s = primary; *s; s++){
      if(*s < '0' || *s > '9') return -1;
      gid = gid*10 + *s-'0';
    }
    if(!gid || gid > ID_MAX) return -1;
  }
  if(password_pair("Set the local user password", userpass) < 0) return -1;
  header("Administrator privileges");
  line(4, "Grant this user full root command access through doas?");
  line(5, "Only grant this to a trusted administrator (default no)");
  line(7, "administrator (y/n): ");
  if(inputline(answer, sizeof(answer)-1) == ERR) return -1;
  if(answer[0] && strcmp(answer, "y") && strcmp(answer, "n")) return -1;
  administrator = !strcmp(answer, "y");
  return 0;
}

static int
eligible(const struct diskinfo *d)
{
  return d->sectors != ~0U && d->sectors > DC_START + DC_MIN &&
    (d->flags & DC_READY) && !(d->flags & (DC_ACTIVE | DC_BOOT_DISK));
}

static void
name(const struct diskinfo *d, char *out, size_t len)
{
  snprintf(out, len, "%s%u", d->type == DC_USB ? "usb" : d->type == DC_AHCI ? "sd" : "hd", d->index);
}

static int
choice_input(char *input, int max)
{
  int c;
  refresh();
  c = getch();
  if(c == KEY_UP || c == KEY_DOWN)
    return c;
  if(c == ERR || ungetch(c) == ERR)
    return ERR;
  return inputline(input, max);
}

static int
choose(void)
{
  int selected = 0, perpage = LINES - 10;
  char text[128], input[32], disk[16];
  while(selected < count && !eligible(&disks[ids[selected]])) selected++;
  if(selected == count) return -1;
  for(;;){
    int page = selected / perpage * perpage;
    header("1. Select an installation target disk");
    line(3, "    disk      capacity      status");
    for(int i = 0; i < perpage && page+i < count; i++){
      struct diskinfo *d = &disks[ids[page+i]];
      name(d, disk, sizeof(disk));
      snprintf(text, sizeof(text), "%c   %-6s %8u MiB  %s", page+i == selected ? '>' : ' ', disk, d->sectors/2048,
               d->flags & DC_BOOT_DISK ? "boot disk protected" :
               d->flags & DC_ACTIVE ? "active protected" :
               eligible(d) ? "available target" : "protected");
      if(page+i == selected) standout();
      line(4+i, text);
      if(page+i == selected) standend();
    }
    line(LINES-4, "Up/down select   Enter accepts   q quit");
    line(LINES-3, "Or type an exact disk name");
    line(LINES-2, "disk: ");
    int key = choice_input(input, sizeof(input)-1);
    if(key == ERR) return -1;
    if(key == KEY_UP || key == KEY_DOWN){
      int direction = key == KEY_UP ? -1 : 1;
      for(int i = selected+direction; i >= 0 && i < count; i += direction)
        if(eligible(&disks[ids[i]])){ selected = i; break; }
      continue;
    }
    if(!strcmp(input, "q")) return -1;
    if(!input[0]) return ids[selected];
    for(int i = 0; i < count; i++){
      name(&disks[ids[i]], disk, sizeof(disk));
      if(!strcmp(input, disk) && eligible(&disks[ids[i]])) return ids[i];
    }
    header("Invalid or protected disk");
    line(4, "Only inactive non boot disks can be written");
    line(6, "Press Enter to return");
    if(inputline(input, sizeof(input)-1) == ERR) return -1;
  }
}

static int stage, stages;

static const char *
step_name(char *const args[])
{
  if(!strcmp(args[0], "/bin/fdisk")) return "Prepare target partition";
  if(!strcmp(args[0], "/bin/newfs")) return "Create ext2 filesystem";
  if(!strcmp(args[0], "/bin/mkfs.rfs")) return "Create RockFS v2 filesystem";
  if(!strcmp(args[0], "/bin/mount")) return "Mount target filesystem";
  if(!strcmp(args[0], "/bin/pax"))
    return !strcmp(args[2], "/sets/base.tar.gz") ? "Extract base system" : "Extract development SDK";
  if(!strcmp(args[0], "/bin/umount")) return "Unmount target filesystem";
  if(!strcmp(args[0], "/bin/fsck") || !strcmp(args[0], "/bin/fsck.rfs")) return "Verify filesystem offline";
  if(!strcmp(args[0], "/bin/installboot")) return "Install BIOS bootloader";
  return "Synchronize disks";
}

static int
run(char *const args[])
{
  int status;
  pid_t pid;
  time_t start = time(NULL);
  if(stages)
    printf("\n[%d/%d] %s (%s)\n", ++stage, stages, step_name(args), args[0]);
  else
    printf("\n%s\n", args[0]);
  fflush(stdout);
  pid = fork();
  if(pid < 0){ perror("fork"); return -1; }
  if(!pid){
    execve(args[0], args, environ);
    perror(args[0]);
    _exit(127);
  }
  while(waitpid(pid, &status, 0) < 0){
    if(errno != EINTR){ perror("waitpid"); return -1; }
  }
  if(!WIFEXITED(status) || WEXITSTATUS(status)){
    fprintf(stderr, "install: %s failed\n", args[0]);
    return -1;
  }
  time_t end = time(NULL);
  if(start != (time_t)-1 && end >= start){
    printf("completed in %ld seconds\n", (long)(end-start));
    fflush(stdout);
  }
  return 0;
}

static int
configure(const char *host)
{
  FILE *f = fopen("/mnt/etc/hostname", "w");
  int bad;
  if(!f){ perror("hostname"); return -1; }
  bad = fprintf(f, "%s\n", host) < 0;
  if(fclose(f) < 0) bad = 1;
  if(bad){ fprintf(stderr, "install: cannot write hostname\n"); return -1; }
  if(rootpass[0] && account(ACCOUNT_TARGET | ACCOUNT_SETUP, "root", "", rootpass) < 0){
    fprintf(stderr, "install: cannot set target root password\n");
    return -1;
  }
  if(username[0] && account(ACCOUNT_TARGET | ACCOUNT_ADD, username, primary, userpass) < 0){
    fprintf(stderr, "install: cannot create target account\n");
    return -1;
  }
  if(administrator){
    f = fopen("/mnt/etc/doas.conf", "w");
    if(!f) return -1;
    bad = fprintf(f, "permit %s as root\n", username) < 0;
    if(fclose(f) < 0) bad = 1;
    if(bad) return -1;
  }
  return 0;
}

static int
install(const char *disk, char *part, const char *host, int withsdk, int small, int rockfs)
{
  char *partition[] = {"/bin/fdisk", "-iy", (char *)disk, NULL};
  char *quick[] = {"/bin/fdisk", "-iy", "-m", "2048", (char *)disk, NULL};
  char *format[] = {rockfs ? "/bin/mkfs.rfs" : "/bin/newfs", part, NULL};
  char *check[] = {rockfs ? "/bin/fsck.rfs" : "/bin/fsck", part, NULL};
  char *mount[] = {"/bin/mount", part, "/mnt", NULL};
  char *unmount[] = {"/bin/umount", "/mnt", NULL};
  char *base[] = {"/bin/pax", "-rzf", "/sets/base.tar.gz", "-C", "/mnt", NULL};
  char *sdk[] = {"/bin/pax", "-rzf", "/sets/sdk.tar.gz", "-C", "/mnt/usr", NULL};
  char *boot[] = {"/bin/installboot", "/sets/xv6.img", (char *)disk, NULL};
  char *sync[] = {"/bin/sync", NULL};
  int bad;
  stages = 9 + withsdk;
  stage = 0;
  if(run(small ? quick : partition) || run(format) || run(mount)) return -1;
  bad = run(base) || (withsdk && run(sdk)) || configure(host) || run(sync);
  if(run(unmount) || bad) return -1;
  if(run(check) || run(boot) || run(sync)) return -1;
  return 0;
}

int
main(int argc, char **argv)
{
  struct diskboot boot;
  struct diskinfo now;
  char disk[16], part[20], hostname[P9_HOSTNAME_MAX+1], input[64], expected[32], text[128];
  char *verify[] = {"/bin/sha256", "-C", "SHA256SUMS", "base.tar.gz", "sdk.tar.gz", "xv6.img", NULL};
  (void)argv;
  if(argc != 1 || getuid() || diskctl(DC_BOOT, 0, 0, 1, &boot) < 0 || !boot.live || boot.identified != 1){
    fprintf(stderr, "install: requires root on uniquely identified live installation media\n"); return 1;
  }
  if(!isatty(0) || !isatty(1)){
    fprintf(stderr, "install: requires an interactive terminal\n"); return 1;
  }
  if(chdir("/sets") < 0 || run(verify)){
    fprintf(stderr, "install: installation sets missing or invalid\n"); return 1;
  }
  if(chdir("/") < 0) return 1;
  for(int i = 0; i < DC_MAX; i++)
    if(diskctl(DC_INFO, i, 0, 1, &disks[i]) == 0) ids[count++] = i;
  int available = 0;
  for(int i = 0; i < count; i++) available += eligible(&disks[ids[i]]);
  if(!available){ fprintf(stderr, "install: no eligible target disk\n"); return 1; }
  if(screen() < 0){ fprintf(stderr, "install: terminal setup failed\n"); return 1; }
  atexit(leave_screen);
  atexit(wipe_passwords);
  int id = choose();
  if(id < 0) return 1;
  name(&disks[id], disk, sizeof(disk));
  snprintf(part, sizeof(part), "%sp1", disk);
  int large = disks[id].sectors - DC_START - 1 >= 2048U*2048U;
  int small = large, rockfs = 0;
  for(;;){
    header("2. Filesystem and boot configuration");
    line(4, "Ext2 (default) or experimental RockFS v2, BIOS boot");
    if(large){
      if(small) standout();
      line(6, "  2 GiB system partition (fast install)");
      if(small) standend();
    }
    if(!small) standout();
    line(7, "  Full disk system partition");
    if(!small) standend();
    if(large) line(9, "Fast layout leaves remaining space unallocated");
    line(LINES-4, "Up/down select   Enter accepts   q quit");
    line(LINES-3, "ext2 / small / rfs / rfs-small (experimental)");
    line(LINES-2, "filesystem: ");
    int key = choice_input(input, sizeof(input)-1);
    if(key == ERR) return 1;
    if(key == KEY_UP || key == KEY_DOWN){ if(large) small = !small; continue; }
    if(!strcmp(input, "q")) return 1;
    if(!input[0]) break;
    if(!strcmp(input, "ext2")){ small = 0; break; }
    if(!strcmp(input, "rfs")){ rockfs = 1; small = 0; break; }
    if(large && !strcmp(input, "rfs-small")){ rockfs = 1; small = 1; break; }
    if(large && !strcmp(input, "small")){ small = 1; break; }
  }
  for(;;){
    header("3. System configuration");
    line(4, "Enter hostname (default " P9_DEFAULT_HOSTNAME ") or ! to cancel");
    line(6, "hostname: ");
    if(inputline(hostname, COLS-15 < P9_HOSTNAME_MAX ? COLS-15 : P9_HOSTNAME_MAX) == ERR || !strcmp(hostname, "!")) return 1;
    if(!hostname[0]) strcpy(hostname, P9_DEFAULT_HOSTNAME);
    if(p9_valid_hostname(hostname)) break;
    line(8, "Invalid hostname. Press Enter to retry");
    if(inputline(input, sizeof(input)-1) == ERR) return 1;
  }
  int withsdk = 0;
  for(;;){
    header("4. Select installation sets");
    line(4, "Base system includes the X11 desktop and Window Maker");
    if(!withsdk) standout();
    line(6, "  Base system only");
    if(!withsdk) standend();
    if(withsdk) standout();
    line(7, "  Base system and SDK");
    if(withsdk) standend();
    line(LINES-4, "Up/down select   Enter accepts   q quit");
    line(LINES-3, "Or type y for SDK or n for base only");
    line(LINES-2, "sdk: ");
    int key = choice_input(input, sizeof(input)-1);
    if(key == ERR) return 1;
    if(key == KEY_UP || key == KEY_DOWN){ withsdk = !withsdk; continue; }
    if(!strcmp(input, "q")) return 1;
    if(!input[0]) break;
    if(!strcmp(input, "n")){ withsdk = 0; break; }
    if(!strcmp(input, "y")){ withsdk = 1; break; }
  }
  if(accounts() < 0) return 1;
  header("WARNING: all existing data on the target will be lost");
  snprintf(text, sizeof(text), "disk: %s (%u MiB)  entire disk", disk, disks[id].sectors/2048);
  line(4, text);
  snprintf(text, sizeof(text), "filesystem: %s   hostname: %s", rockfs ? "RockFS v2" : "ext2", hostname);
  line(5, text);
  snprintf(text, sizeof(text), "partition: %u MiB (includes native journal)",
           p9f_partition(small ? 2048U*2048U : disks[id].sectors-DC_START-1)/2048);
  line(6, text);
  snprintf(expected, sizeof(expected), "erase %s", disk);
  snprintf(text, sizeof(text), "Type exactly %s to continue", expected);
  line(7, text);
  line(8, withsdk ? "sets: base and SDK" : "sets: base only");
  line(9, "confirmation: ");
  if(inputline(input, sizeof(input)-1) == ERR || strcmp(input, expected)) return 1;
  leave_screen();
  if(diskctl(DC_INFO, id, 0, 1, &now) < 0 || !eligible(&now) ||
     memcmp(&now, &disks[id], sizeof(now))){
    fprintf(stderr, "install: target changed; refusing to write\n"); return 1;
  }
  time_t started = time(NULL);
  if(install(disk, part, hostname, withsdk, small, rockfs) < 0){
    diskctl(DC_REVOKE, id, 0, 1, &now);
    fprintf(stderr, "install: incomplete installation; do not boot the target\n"); return 1;
  }
  time_t finished = time(NULL);
  if(started != (time_t)-1 && finished >= started)
    printf("\nTotal disk installation time: %ld seconds\n", (long)(finished-started));
  printf("\nInstallation completed. Remove installation media before rebooting.\n");
  if(rootpass[0])
    printf("The installed root password and selected accounts are configured.\n");
  else
    printf("The root password is configured on first boot.\n");
  return 0;
}
