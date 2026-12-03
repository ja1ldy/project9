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
#include "../../include/ip4wire.h"
#include "sets.h"

extern int account(int, const char *, const char *, const char *);

extern int diskctl(int, int, int, int, void *);

static int active;
static SCREEN *terminal;
static int viewrows, viewtop, viewleft, viewwidth, colors;
enum { background_pair=1, dialog_pair, shadow_pair, title_pair, selected_pair };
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
  viewrows = LINES < 22 ? LINES : 22;
  viewtop = (LINES-viewrows)/2;
  viewwidth = COLS-2 < 72 ? COLS-2 : 72;
  viewleft = (COLS-viewwidth)/2;
  colors = has_colors() && start_color()==OK && COLORS>=8 && COLOR_PAIRS>selected_pair &&
    init_pair(background_pair,COLOR_CYAN,COLOR_BLUE)==OK &&
    init_pair(dialog_pair,COLOR_BLACK,COLOR_WHITE)==OK &&
    init_pair(shadow_pair,COLOR_BLACK,COLOR_BLACK)==OK &&
    init_pair(title_pair,COLOR_BLUE,COLOR_WHITE)==OK &&
    init_pair(selected_pair,COLOR_WHITE,COLOR_BLUE)==OK;
  clear();
  return 0;
}

static void
line(int y, const char *s)
{
  move(viewtop+y, viewleft+2);
  addnstr(s, viewwidth-4);
}

static void
highlight(int on)
{
  if(colors) attrset(COLOR_PAIR(on ? selected_pair : dialog_pair));
  else if(on) standout();
  else standend();
}

static void
header(const char *s)
{
  bkgdset(' ' | (colors ? COLOR_PAIR(background_pair) : A_NORMAL));
  erase();
  clearok(stdscr, TRUE);
  move(0, 2);
  addstr("Project9 installer");
  if(viewtop>1) mvhline(1,2,'-',COLS-4);
  if(colors && viewleft+viewwidth+2<=COLS && viewtop+viewrows<LINES){
    attrset(COLOR_PAIR(shadow_pair));
    for(int y=2;y<=viewrows;y++) mvhline(viewtop+y,viewleft+2,' ',viewwidth);
  }
  bkgdset(' ' | (colors ? COLOR_PAIR(dialog_pair) : A_NORMAL));
  attrset(colors ? COLOR_PAIR(dialog_pair) : A_NORMAL);
  for(int y=1;y<viewrows;y++) mvhline(viewtop+y,viewleft,' ',viewwidth);
  for(int y=2;y<viewrows-1;y++){
    mvaddch(viewtop+y,viewleft,'|');
    mvaddch(viewtop+y,viewleft+viewwidth-1,'|');
  }
  for(int y=1;y<viewrows;y+=viewrows-2){
    mvhline(viewtop+y,viewleft+1,'-',viewwidth-2);
    mvaddch(viewtop+y,viewleft,'+');
    mvaddch(viewtop+y,viewleft+viewwidth-1,'+');
  }
  if(colors)attrset(COLOR_PAIR(title_pair)|A_BOLD);
  else attrset(A_BOLD);
  line(2,s);
  attrset(colors ? COLOR_PAIR(dialog_pair) : A_NORMAL);
  mvaddnstr(viewtop+viewrows-1,viewleft+2," Esc cancels before confirmation ",viewwidth-4);
}

static int
inputline(char *s,int max)
{
  int n=0,y,x,overflow=0;
  getyx(stdscr,y,x);
  int width=viewleft+viewwidth-x-2;
  if(max<0 || width<1)return ERR;
  s[0]=0;
  for(;;){
    refresh();
    int c=getch();
    if(c==ERR || c==3 || c==4 || c==27)return ERR;
    if(c=='\n' || c=='\r' || c==KEY_ENTER)return overflow?ERR:OK;
    if(c==KEY_BACKSPACE || c==8 || c==127){
      if(overflow){overflow--;continue;}
      if(!n)continue;
      s[--n]=0;
    } else if(c>=32 && c<127){
      if(n==max){if(overflow<1000000)overflow++;beep();continue;}
      s[n++]=c;s[n]=0;
    } else continue;
    /* keep the cursor inside the dialog without shortening valid input */
    int start=n>=width?n-width+1:0;
    mvhline(y,x,' ',width);
    mvaddnstr(y,x,s+start,width-1);
    move(y,x+n-start);
  }
}

static int choice_input(char *, int);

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
  char again[ACCOUNT_PASSWORD], input[8];
  for(;;){
    memset(again,0,sizeof again);
    header(label);
    line(4, "Password (12 to 96 characters, input hidden): ");
    int n = secret(password);
    if(n < 0) return -1;
    line(6, "Retype password: ");
    int m = secret(again);
    int ok = n >= ACCOUNT_MIN_PASSWORD && n == m && !strcmp(password, again);
    volatile char *p = again;
    for(size_t i = 0; i < sizeof(again); i++) p[i] = 0;
    if(ok)return 0;
    p=password;
    for(size_t i=0;i<ACCOUNT_PASSWORD;i++)p[i]=0;
    if(m<0)return -1;
    line(8, "Passwords do not match or are too short");
    line(10, "Press Enter to retry or Esc to cancel: ");
    if(inputline(input,sizeof(input)-1)==ERR)return -1;
  }
}

static int
accounts(void)
{
  char answer[8];
  int choice=1;
  for(;;){
    header("6. Account configuration");
    highlight(choice==0);
    line(4, choice==0?"> p: set passwords and optional local user":"  p: set passwords and optional local user");
    highlight(choice==1);
    line(5, choice==1?"> n: defer account setup to first boot (default)":"  n: defer account setup to first boot (default)");
    highlight(0);
    line(7, "Up/down select, Enter accepts");
    line(8, "accounts: ");
    int key=choice_input(answer,sizeof(answer)-1);
    if(key==ERR)return -1;
    if(key==KEY_UP || key==KEY_DOWN){choice=1-choice;continue;}
    if(!answer[0]){if(choice)return 0;break;}
    if(!strcmp(answer,"n"))return 0;
    if(!strcmp(answer,"p"))break;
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
  int selected = 0, perpage = viewrows - 10;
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
      if(page+i == selected) highlight(1);
      line(4+i, text);
      if(page+i == selected) highlight(0);
    }
    line(viewrows-4, "Up/down select   Enter accepts   q quit");
    line(viewrows-3, "Or type an exact disk name");
    line(viewrows-2, "disk: ");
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
static volatile sig_atomic_t interrupted;

static void
cancel_install(int sig)
{
  (void)sig;
  interrupted = 1;
}
static struct setsize sizes[SET_COUNT];
static char network[80] = "manual";
static const char *const profiles[] = {"minimal", "desktop", "server", "development", "custom"};

static int run(char *const args[]);

static int
verify_sets(void)
{
  char archives[SET_COUNT][32];
  char *args[SET_COUNT+6] = {"/bin/sha256", "-C", "SHA256SUMS", "sets.info", "xv6.img"};
  for(int i = 0; i < SET_COUNT; i++){
    snprintf(archives[i], sizeof(archives[i]), "%s.tar.gz", setnames[i]);
    args[i+5] = archives[i];
  }
  if(run(args)) return -1;
  FILE *f = fopen("sets.info", "r");
  if(!f) return -1;
  int bad = setread(f, sizes);
  if(fclose(f) < 0) bad = -1;
  return bad;
}


static const char *
step_name(char *const args[])
{
  if(!strcmp(args[0], "/bin/fdisk")) return "Prepare target partition";
  if(!strcmp(args[0], "/bin/newfs")) return "Create ext2 filesystem";
  if(!strcmp(args[0], "/bin/mkfs.rfs")) return "Create RockFS v2 filesystem";
  if(!strcmp(args[0], "/bin/mount")) return "Mount target filesystem";
  if(!strcmp(args[0], "/bin/pax"))
    return args[2];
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
    /* finish the current disk operation before honoring cancellation */
    if(stages && (signal(SIGINT,SIG_IGN)==SIG_ERR || signal(SIGTERM,SIG_IGN)==SIG_ERR ||
                  signal(SIGHUP,SIG_IGN)==SIG_ERR)) _exit(127);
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
step(char *const args[])
{
  return interrupted || run(args) || interrupted ? -1 : 0;
}

static int
choose_sets(unsigned int sectors, int rockfs, unsigned int *selected, int *profile)
{
  char input[32], text[128];
  int choice = 1;
  for(;;){
    header("4. Select installation profile");
    for(int i = 0; i < 5; i++){
      if(i == choice) highlight(1);
      struct setsize budget = setbudget(setprofile(i), sizes);
      snprintf(text, sizeof(text), "%c %-12s %u MiB%s", i == choice ? '>' : ' ', profiles[i], (budget.blocks+255)/256,
               i == 4 ? " starting with base" : setfits(sectors, rockfs, budget) ? "" : " (too large)");
      line(4+i, text);
      if(i == choice) highlight(0);
    }
    line(viewrows-4, "Up/down select   Enter accepts   q quit");
    line(viewrows-3, "Or type a profile name");
    line(viewrows-2, "profile: ");
    int key = choice_input(input, sizeof(input)-1);
    if(key == ERR || (key == OK && !strcmp(input,"q"))) return -1;
    if(key == KEY_UP || key == KEY_DOWN){
      choice = (choice + (key == KEY_UP ? 4 : 1))%5;
      continue;
    }
    if(input[0]){
      int i;
      for(i = 0; i < 5; i++) if(!strcmp(input,profiles[i])) break;
      if(i == 5) continue;
      choice = i;
    }
    unsigned int mask = setprofile(choice);
    if(choice == 4){
      int component=1;
      for(;;){
        header("Custom components (base always installed)");
        for(int i=1;i<SET_COUNT;i++){
          snprintf(text,sizeof(text),"%c [%c] %-16s",i==component?'>':' ',mask & SET_BIT(i)?'x':' ',setnames[i]);
          if(i==component)highlight(1);
          move(viewtop+4+(i-1)/2,viewleft+2+((i-1)%2)*24);
          addnstr(text,22);
          if(i==component)highlight(0);
        }
        struct setsize budget = setbudget(mask,sizes);
        snprintf(text,sizeof(text),"Budget: %u MiB%s", (budget.blocks+255)/256,
                 setfits(sectors,rockfs,budget) ? "" : " (too large)");
        line(10,text);
        line(viewrows-4,"Dependencies added/removed automatically");
        line(viewrows-3,"Arrows/Space toggle, Enter done, q cancel");
        line(viewrows-2,"component: ");
        refresh();
        int key=getch();
        if(key==KEY_UP || key==KEY_DOWN || key==KEY_LEFT || key==KEY_RIGHT){
          int n=SET_COUNT-1, delta=key==KEY_UP?-2:key==KEY_DOWN?2:key==KEY_LEFT?-1:1;
          component=1+(component-1+n+delta)%n;
          continue;
        }
        if(key==' '){mask=settoggle(mask,component);continue;}
        if(key==ERR || ungetch(key)==ERR || inputline(input,sizeof(input)-1)==ERR || !strcmp(input,"q"))return -1;
        if(!input[0])break;
        for(int i=1;i<SET_COUNT;i++)if(!strcmp(input,setnames[i]))mask=settoggle(mask,i);
      }
    }
    if(setfits(sectors, rockfs, setbudget(mask, sizes))){
      *selected = mask;
      *profile = choice;
      return 0;
    }
    header("Selected sets do not fit the target partition");
    line(4,"Choose fewer components or a larger target");
    line(6,"Press Enter to return to profiles");
    if(inputline(input,sizeof(input)-1)==ERR) return -1;
  }
}

static int
network_setup(void)
{
  char input[16], addr[16], mask[16], gateway[16], dns[16];
  const char *const options[]={"manual","dhcp","static"};
  const char *const labels[]={"manual: configure networking later (default)","dhcp: request IPv4 lease at startup","static: enter IPv4 settings"};
  int choice=0;
  for(;;){
    header("5. Network configuration");
    for(int i=0;i<3;i++){
      char text[64];
      snprintf(text,sizeof text,"%c %s",i==choice?'>':' ',labels[i]);
      if(i==choice)highlight(1);
      line(4+i,text);
      if(i==choice)highlight(0);
    }
    line(8,"Up/down select, Enter accepts");
    line(9,"network: ");
    int key=choice_input(input,sizeof(input)-1);
    if(key==ERR)return -1;
    if(key==KEY_UP || key==KEY_DOWN){choice=(choice+(key==KEY_UP?2:1))%3;continue;}
    if(!strcmp(input,"q"))return -1;
    if(!input[0])strcpy(input,options[choice]);
    if(!strcmp(input,"manual"))return 0;
    if(!strcmp(input,"dhcp")){ strcpy(network,"dhcp"); return 0; }
    if(strcmp(input,"static")) continue;
    header("Static IPv4 configuration (0.0.0.0 for no gateway/DNS)");
    line(4,"address: ");
    if(inputline(addr,sizeof(addr)-1)==ERR) return -1;
    line(5,"netmask: ");
    if(inputline(mask,sizeof(mask)-1)==ERR) return -1;
    line(6,"gateway: ");
    if(inputline(gateway,sizeof(gateway)-1)==ERR) return -1;
    line(7,"nameserver: ");
    if(inputline(dns,sizeof(dns)-1)==ERR) return -1;
    unsigned int a,m,g,d;
    if(!ip4parse(addr,&a) && !ip4parse(mask,&m) && !ip4parse(gateway,&g) && !ip4parse(dns,&d) &&
       ip4mask(m) && ip4unicast(a) && (m>=0xfffffffeU || ((a&~m) && (a&~m)!=~m)) &&
       (!g || (ip4unicast(g) && g!=a && !((g^a)&m) && (m>=0xfffffffeU || ((g&~m) && (g&~m)!=~m)))) &&
       (!d || ip4unicast(d))){
      snprintf(network,sizeof(network),"static %s %s %s %s",addr,mask,gateway,dns);
      return 0;
    }
    line(9,"Invalid IPv4 configuration. Press Enter to retry");
    line(10," ");
    if(inputline(input,sizeof(input)-1)==ERR) return -1;
  }
}

static int
review(unsigned int selected)
{
  char input[16], text[128];
  header("7. Review selected installation components");
  for(int i=0;i<SET_COUNT;i+=2){
    if(i+1 < SET_COUNT)
      snprintf(text,sizeof(text),"[%c] %-12s [%c] %s",
               selected & SET_BIT(i)?'x':' ',setnames[i],
               selected & SET_BIT(i+1)?'x':' ',setnames[i+1]);
    else
      snprintf(text,sizeof(text),"[%c] %s",selected & SET_BIT(i)?'x':' ',setnames[i]);
    line(4+i/2,text);
  }
  if(!strncmp(network,"static ",7)){
    char a[16],m[16],g[16],d[16];
    if(sscanf(network+7,"%15s %15s %15s %15s",a,m,g,d)!=4) return -1;
    snprintf(text,sizeof(text),"IPv4 %s mask %s",a,m); line(10,text);
    snprintf(text,sizeof(text),"gateway %s DNS %s",g,d); line(11,text);
  } else {
    snprintf(text,sizeof(text),"network: %s",network); line(10,text);
  }
  line(viewrows-3,"Enter to review destructive confirmation; Esc cancels");
  line(viewrows-2,"review: ");
  return inputline(input,sizeof(input)-1)==ERR || input[0] ? -1 : 0;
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
  f = fopen("/mnt/etc/net.conf", "w");
  if(!f){ perror("net.conf"); return -1; }
  bad = fprintf(f, "%s\n", network) < 0;
  if(fclose(f) < 0) bad = 1;
  if(bad) return -1;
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
install(const char *disk, char *part, const char *host, unsigned int selected, unsigned int mib, int rockfs)
{
  char *partition[] = {"/bin/fdisk", "-iy", (char *)disk, NULL};
  char amount[16];
  snprintf(amount, sizeof(amount), "%u", mib);
  char *quick[] = {"/bin/fdisk", "-iy", "-m", amount, (char *)disk, NULL};
  char *format[] = {rockfs ? "/bin/mkfs.rfs" : "/bin/newfs", part, NULL};
  char *check[] = {rockfs ? "/bin/fsck.rfs" : "/bin/fsck", part, NULL};
  char *mount[] = {"/bin/mount", part, "/mnt", NULL};
  char *unmount[] = {"/bin/umount", "/mnt", NULL};
  char *boot[] = {"/bin/installboot", "/sets/xv6.img", (char *)disk, NULL};
  char *sync[] = {"/bin/sync", NULL};
  int bad;
  stages = 8;
  for(int i=0;i<SET_COUNT;i++) if(selected & SET_BIT(i)) stages++;
  stage = 0;
  if(step(mib ? quick : partition) || step(format) || interrupted || run(mount)) return -1;
  bad = interrupted;
  for(int i=0;i<SET_COUNT && !bad;i++){
    if(!(selected & SET_BIT(i))) continue;
    char path[48];
    snprintf(path,sizeof(path),"/sets/%s.tar.gz",setnames[i]);
    char *extract[] = {"/bin/pax", "-rzf", path, "-C", i==SET_SDK ? "/mnt/usr" : "/mnt", NULL};
    bad = step(extract);
  }
  if(!bad) bad = interrupted || configure(host) || step(sync);
  if(run(unmount) || bad || interrupted) return -1;
  if(step(check) || step(boot) || step(sync)) return -1;
  return 0;
}

int
main(int argc, char **argv)
{
  struct diskboot boot;
  struct diskinfo now;
  char disk[16], part[20], hostname[P9_HOSTNAME_MAX+1], input[64], expected[32], text[128];
  (void)argv;
  if(argc != 1 || getuid() || diskctl(DC_BOOT, 0, 0, 1, &boot) < 0 || !boot.live || boot.identified != 1){
    fprintf(stderr, "install: requires root on uniquely identified live installation media\n"); return 1;
  }
  if(!isatty(0) || !isatty(1)){
    fprintf(stderr, "install: requires an interactive terminal\n"); return 1;
  }
  if(chdir("/sets") < 0 || verify_sets()){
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
  unsigned int mib = large ? 2048 : 0;
  int rockfs = 0, fschoice = 0;
  for(;;){
    const char *const layouts[] = {"ext2 - 2 GiB (fast install)", "ext2 - full disk",
                                  "RockFS v2 - 2 GiB (experimental)", "RockFS v2 - full disk (experimental)"};
    header("2. Filesystem and boot configuration");
    line(4, "Choose a filesystem and partition layout");
    for(int i=0;i<(large?4:2);i++){
      int layout=large?i:2*i+1;
      snprintf(text,sizeof(text),"%c %s",i==fschoice?'>':' ',layouts[layout]);
      if(i==fschoice)highlight(1);
      line(6+i,text);
      if(i==fschoice)highlight(0);
    }
    if(large) line(10, "Fast layout leaves remaining space unallocated");
    line(viewrows-4, "Up/down select   Enter accepts   q quit");
    line(viewrows-3, large ? "ext2 / small / rfs / rfs-small / ext2 N / rfs N" : "ext2 / rfs / ext2 N / rfs N");
    line(viewrows-2, "filesystem: ");
    int key = choice_input(input, sizeof(input)-1);
    if(key == ERR) return 1;
    if(key == KEY_UP || key == KEY_DOWN){
      int n=large?4:2;
      fschoice=(fschoice+(key==KEY_UP?n-1:1))%n;
      continue;
    }
    if(!strcmp(input, "q")) return 1;
    if(!input[0]){
      rockfs=large?fschoice>=2:fschoice==1;
      mib=large && !(fschoice%2)?2048:0;
      break;
    }
    if(!strcmp(input, "ext2")){ mib = 0; break; }
    if(!strcmp(input, "rfs")){ rockfs = 1; mib = 0; break; }
    if(large && !strcmp(input, "rfs-small")){ rockfs = 1; mib = 2048; break; }
    if(large && !strcmp(input, "small")){ mib = 2048; break; }
    if(!strncmp(input,"ext2 ",5) || !strncmp(input,"rfs ",4)){
      const char *p = input + (input[0]=='r' ? 4 : 5);
      unsigned int n;
      if(!setnumber(&p,(disks[id].sectors-DC_START-1)/2048,&n) && !*p && n>=16){
        mib=n; rockfs=input[0]=='r'; break;
      }
    }
  }
  for(;;){
    header("3. System configuration");
    line(4, "Enter hostname (default " P9_DEFAULT_HOSTNAME ") or ! to cancel");
    line(6, "hostname: ");
    if(inputline(hostname,P9_HOSTNAME_MAX) == ERR || !strcmp(hostname, "!")) return 1;
    if(!hostname[0]) strcpy(hostname, P9_DEFAULT_HOSTNAME);
    if(p9_valid_hostname(hostname)) break;
    line(8, "Invalid hostname. Press Enter to retry");
    if(inputline(input, sizeof(input)-1) == ERR) return 1;
  }
  unsigned int selected;
  int profile;
  unsigned int sectors = mib ? mib*2048U : disks[id].sectors-DC_START-1;
  if(choose_sets(sectors,rockfs,&selected,&profile)<0 || network_setup()<0) return 1;
  if(accounts() < 0 || review(selected) < 0) return 1;
  header("WARNING: all existing data on the target will be lost");
  snprintf(text, sizeof(text), "disk: %s (%u MiB)  entire disk", disk, disks[id].sectors/2048);
  line(4, text);
  snprintf(text, sizeof(text), "filesystem: %s   partition: %u MiB", rockfs ? "RockFS v2" : "ext2", p9f_partition(sectors)/2048);
  line(5, text);
  snprintf(text, sizeof(text), "hostname: %s", hostname);
  line(6, text);
  struct setsize budget=setbudget(selected,sizes);
  snprintf(text,sizeof(text),"profile: %s   budget: %u MiB",profiles[profile],(budget.blocks+255)/256);
  line(7,text);
  snprintf(text,sizeof(text),"network: %s",!strncmp(network,"static ",7)?"static IPv4":network);
  line(8,text);
  snprintf(text,sizeof(text),"accounts: %s%s",rootpass[0]?"root configured":"first boot",username[0]?" + local user":"");
  line(9,text);
  if(username[0]){
    snprintf(text,sizeof(text),"user: %s   doas: %s",username,administrator?"full root access":"no");
    line(10,text);
  }
  snprintf(expected, sizeof(expected), "erase %s", disk);
  snprintf(text, sizeof(text), "Type exactly %s to continue", expected);
  line(11,text);
  line(12,"confirmation: ");
  if(inputline(input, sizeof(input)-1) == ERR || strcmp(input, expected)) return 1;
  leave_screen();
  if(diskctl(DC_INFO, id, 0, 1, &now) < 0 || !eligible(&now) ||
     memcmp(&now, &disks[id], sizeof(now))){
    fprintf(stderr, "install: target changed; refusing to write\n"); return 1;
  }
  struct sigaction action = { .sa_handler = cancel_install };
  if(sigaction(SIGINT,&action,NULL)<0 || sigaction(SIGTERM,&action,NULL)<0 ||
     sigaction(SIGHUP,&action,NULL)<0){
    fprintf(stderr,"install: cannot establish cancellation handlers\n"); return 1;
  }
  time_t started = time(NULL);
  if(install(disk, part, hostname, selected, mib, rockfs) < 0){
    if(diskctl(DC_REVOKE,id,0,1,&now)<0 && diskctl(DC_INFO,id,0,1,&now)==0 &&
       (now.flags & DC_AUTHORIZED))
      fprintf(stderr,"install: target remains authorized; reboot live media before retrying\n");
    fprintf(stderr, "install: incomplete installation; do not boot the target\n"); return 1;
  }
  time_t finished = time(NULL);
  if(screen()==0){
    header("Installation completed");
    snprintf(text,sizeof text,"Project9 installed successfully on %s",disk);
    line(4,text);
    if(started!=(time_t)-1 && finished>=started){
      snprintf(text,sizeof text,"Total installation time: %ld seconds",(long)(finished-started));
      line(5,text);
    }
    line(7,"Remove installation media before rebooting.");
    line(9,"Press Enter to exit");
    highlight(1);
    mvaddstr(viewtop+11,viewleft+(viewwidth-8)/2,"[  OK  ]");
    highlight(0);
    refresh();
    int key;
    do { key=getch(); } while(key!=ERR && key!='\n' && key!='\r' && key!=KEY_ENTER && key!=27 && key!=3 && key!=4);
    leave_screen();
  }
  if(started != (time_t)-1 && finished >= started)
    printf("\nTotal disk installation time: %ld seconds\n", (long)(finished-started));
  printf("\nInstallation completed. Remove installation media before rebooting.\n");
  if(rootpass[0])
    printf("The installed root password and selected accounts are configured.\n");
  else
    printf("The root password is configured on first boot.\n");
  return 0;
}
