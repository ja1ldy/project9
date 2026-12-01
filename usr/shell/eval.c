/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "sh.h"
#include "user.h"
#include "mode.h"
#include "fcntl.h"
#include "tty.h"
#include "wait.h"
#include "p9abi.h"

extern int fcntl(int, int, int);

enum { FLOW_NONE, FLOW_BREAK, FLOW_CONTINUE };
struct job {
  int pid, done, status;
};
static struct job jobs[NPROC];
static int subdepth;
static char **owned_positionals;
static int owned_count;
static int loopdepth, flow;
static int eval(struct command *);
static int worker(struct command *);
static int simple(struct command *, int);
static int simple_run(struct command *, struct word *, char **, int, int);
static void reset_worker(void);

static int
problem(const char *message)
{
  printf(2, "pksh: %s\n", message);
  return 1;
}

static int
statuscode(int status)
{
  if(WIFEXITED(status))
    return WEXITSTATUS(status);
  if(WIFSIGNALED(status))
    return 128 + WTERMSIG(status);
  return 1;
}

static int
child_status(int pid)
{
  int status, result;

  do {
    result = waitpid(pid, &status, 0);
  } while(result == -P9_EINTR && !sh_interrupted);
  if(result != pid)
    return sh_interrupted ? 130 : 1;
  return statuscode(status);
}

void
report_jobs(int show)
{
  int i, state, status;

  for(i = 0; i < NPROC; i++){
    if(!jobs[i].pid || jobs[i].done)
      continue;
    state = jobctlx(jobs[i].pid, JOB_POLL, &status);
    if(state == 0){
      jobs[i].done = 1;
      jobs[i].status = statuscode(status);
      if(show)
        printf(1, "[%d] Done\n", jobs[i].pid);
    } else if(state < 0){
      jobs[i].pid = 0;
    } else if(show){
      printf(1, "[%d] %s\n", jobs[i].pid,
             state == JOB_STOPPED ? "Stopped" : "Running");
    }
  }
}

static int
wait_job(int slot)
{
  int state, status;

  if(jobs[slot].done){
    status = jobs[slot].status;
    jobs[slot].pid = 0;
    return status;
  }
  state = jobctlx(jobs[slot].pid, JOB_FOREGROUND, &status);
  if(state == 0 || state < 0)
    jobs[slot].pid = 0;
  if(state == 0)
    return statuscode(status);
  if(state == JOB_STOPPED)
    return 128 + SIGTSTP;
  return sh_interrupted ? 130 : 127;
}

static int
job_command(const char *operation, char **argv, int argc)
{
  int i, slot = -1, mode, state, status, waiting = !strcmp(operation, "wait");
  uint pid = 0;

  if(argc > 2 || (argc == 2 && (parseuint(argv[1], &pid) < 0 || !pid)))
    return problem("expected an optional job PID");
  report_jobs(0);
  if(waiting && !pid){
    for(i = 0; i < NPROC && !sh_interrupted; i++)
      if(jobs[i].pid)
        wait_job(i);
    return sh_interrupted ? 130 : 0;
  }
  for(i = 0; i < NPROC; i++)
    if(jobs[i].pid && (waiting || !jobs[i].done) &&
       (pid ? jobs[i].pid == pid : slot == -1 || jobs[i].pid > jobs[slot].pid))
      slot = i;
  if(slot < 0){
    problem("no such job");
    return waiting ? 127 : 1;
  }
  if(waiting)
    return wait_job(slot);
  mode = !strcmp(operation, "fg") ? JOB_RESUME : JOB_CONT_BACKGROUND;
  state = jobctlx(jobs[slot].pid, mode, &status);
  if(state == JOB_STOPPED)
    printf(1, "[%d] Stopped\n", jobs[slot].pid);
  else if(state == JOB_RUNNING && mode == JOB_CONT_BACKGROUND)
    printf(1, "[%d] Running\n", jobs[slot].pid);
  else if(state <= 0)
    jobs[slot].pid = 0;
  if(state < 0)
    return problem("no such job");
  if(state == 0)
    return statuscode(status);
  return sh_interrupted ? 130 : state == JOB_STOPPED ? 128 + SIGTSTP : 0;
}

static void
reset_worker(void)
{
  sh_interactive = 0;
  sh_interrupted = 0;
  loopdepth = flow = 0;
  memset(jobs, 0, sizeof(jobs));
}

/* an already expanded command must not perform substitutions a second time */
static int
launch_prepared(struct command *c, int background, struct word *arg, char **argv, int argc)
{
  int i, slot = -1, pid, state, status, job = sh_interactive || background;

  if(job){
    report_jobs(0);
    for(i = 0; i < NPROC; i++){
      if(!jobs[i].pid){
        slot = i;
        break;
      }
      if(jobs[i].done && slot == -1)
        slot = i;
    }
    if(slot == -1)
      return problem("job table full");
  }
  pid = job ? forkjob(background ? JOB_BACKGROUND : JOB_FOREGROUND) : fork();
  if(pid < 0)
    return problem("fork failed");
  if(pid == 0){
    reset_worker();
    exitstatus(argv ? simple_run(c, arg, argv, argc, 1) : worker(c));
  }
  if(!job)
    return child_status(pid);
  /* a reaped pid can be reused by the kernel */
  for(i = 0; i < NPROC; i++)
    if(jobs[i].done && jobs[i].pid == pid)
      jobs[i].pid = 0;
  if(background){
    jobs[slot] = (struct job){pid, 0, 0};
    sh_lastjob = pid;
    if(sh_interactive)
      printf(1, "[%d]\n", pid);
    return 0;
  }
  state = jobctlx(pid, JOB_FOREGROUND, &status);
  if(state == JOB_STOPPED){
    jobs[slot] = (struct job){pid, 0, 0};
    printf(1, "[%d] Stopped\n", pid);
    return 128 + SIGTSTP;
  }
  if(state == JOB_RUNNING)
    jobs[slot] = (struct job){pid, 0, 0};
  return state == 0 ? statuscode(status) : sh_interrupted ? 130 : 1;
}

static int
launch(struct command *c, int background)
{
  return launch_prepared(c, background, 0, 0, 0);
}

/* use the oksh io.c savefd convention of a close on exec duplicate */
static int
savefd(int fd)
{
  return fcntl(fd, F_DUPFD_CLOEXEC, 3);
}

struct savedfd {
  int fd, flags;
};

static int
restore(struct savedfd saved[3])
{
  int fd, failed = 0;

  for(fd = 0; fd < 3; fd++){
    if(saved[fd].fd == -1)
      close(fd);
    else if(saved[fd].fd >= 0){
      if(dup2(saved[fd].fd, fd) < 0 || fcntl(fd, F_SETFD, saved[fd].flags) < 0)
        failed = 1;
      close(saved[fd].fd);
    }
  }
  return failed ? problem("cannot restore file descriptor") : 0;
}

static int
redirect(struct redirect *r, struct savedfd *saved)
{
  char *name;
  uint source;
  int fd, result, mode, flags;

  for(; r; r = r->next){
    if(r->fd < 0 || r->fd > 2)
      return problem("invalid redirection descriptor");
    if(saved && saved[r->fd].fd == -2){
      flags = fcntl(r->fd, F_GETFD, 0);
      if(flags == -P9_EBADF){
        saved[r->fd].fd = -1;
      } else if(flags < 0 || (fd = savefd(r->fd)) < 0){
        return problem("cannot save file descriptor");
      } else {
        saved[r->fd] = (struct savedfd){fd, flags};
      }
    }
    if(!(name = expand_word(r->word)))
      return problem("redirection expansion failed");
    result = 0;
    if(r->kind == DUP_FD){
      if(!strcmp(name, "-")){
        close(r->fd);
      } else if(parseuint(name, &source) < 0 || source > 2 || dup2(source, r->fd) < 0){
        result = -1;
      }
    } else {
      mode = r->kind == READ_FILE ? O_RDONLY : O_WRONLY | O_CREATE |
             (r->kind == APPEND_FILE ? O_APPEND : O_TRUNC);
      fd = open(name, mode);
      if(fd < 0)
        result = -1;
      else if(fd != r->fd){
        result = dup2(fd, r->fd);
        close(fd);
      }
    }
    if(result < 0){
      printf(2, "pksh: redirection failed for %s\n", name);
      free(name);
      return 1;
    }
    free(name);
  }
  return 0;
}

enum builtin {
  BI_NONE, BI_CD, BI_UMASK, BI_EXPORT, BI_UNSET, BI_SET, BI_EXIT,
  BI_JOBS, BI_FG, BI_BG, BI_BREAK, BI_CONTINUE, BI_COLON, BI_READ, BI_EXEC, BI_SHIFT, BI_WAIT
};

const char *
sh_builtin_name(int i)
{
  static const char *const names[] = {
    "", "cd", "umask", "export", "unset", "set", "exit", "jobs", "fg", "bg",
    "break", "continue", ":", "read", "exec", "shift", "wait"
  };
  return i >= 0 && (uint)i < sizeof(names)/sizeof(*names) ? names[i] : 0;
}

static enum builtin
builtin(const char *name)
{
  const char *candidate;
  int i;

  for(i = 1; (candidate = sh_builtin_name(i)); i++)
    if(!strcmp(name, candidate))
      return i;
  return BI_NONE;
}

static int
set_export(const char *arg)
{
  int n = assignment(arg), status;
  const char *value;
  char *name;

  if(!n){
    value = lookvar(arg);
    return setvar(arg, value ? value : "", 1);
  }
  if(!(name = malloc(n+1)))
    return -1;
  memmove(name, arg, n);
  name[n] = 0;
  status = setvar(name, arg+n+1, 1);
  free(name);
  return status;
}

static int
readvar(const char *name, int raw)
{
  char c, value[SH_WORD+1];
  const char *ifs = lookvar("IFS");
  int n, used = 0, last = 0, full = 0, escaped = 0, white;

  if(!ifs)
    ifs = " \t\n";
  for(;;){
    n = read(0, &c, 1);
    if(n == -P9_EINTR && !sh_interrupted)
      continue;
    if(n != 1)
      break;
    if(!raw && !escaped && c == '\\'){
      escaped = 1;
      continue;
    }
    if(c == '\n'){
      if(!escaped)
        break;
      escaped = 0;
      continue;
    }
    if(!c){
      full = 1;
      escaped = 0;
      continue;
    }
    white = !escaped && (c == ' ' || c == '\t') && strchr(ifs, c);
    if(!white || used){
      if(used == SH_WORD)
        full = 1;
      else {
        value[used++] = c;
        if(!white)
          last = used;
      }
    }
    escaped = 0;
  }
  if(sh_interrupted)
    return 130;
  if(full || n < 0 || escaped)
    return problem("read failed or input exceeds word limit");
  value[last] = 0;
  if(setvar(name, value, 0) < 0)
    return problem("invalid variable name");
  return n == 0;
}

static int
execute(char **argv)
{
  char *env[MAXENV+1];
  int status, envc = makeenv(env);

  if(envc < 0)
    return problem("environment is too large");
  status = execpath(argv, env, lookvar("PATH"));
  printf(2, "pksh: %s: %s\n", argv[0],
         status == 126 ? "cannot execute" : "command not found");
  freeenv(env, envc);
  return status;
}

static int
set_positionals(char **args, int count)
{
  char **values;
  const char *value;
  int i;

  if(!(values = malloc((count+2)*sizeof(*values))))
    return -1;
  for(i = 0; i <= count; i++){
    value = i ? args[i-1] : sh_positionals[0];
    if(!(values[i] = malloc(strlen(value)+1))){
      freeargs(values, i);
      free(values);
      return -1;
    }
    strcpy(values[i], value);
  }
  values[count+1] = 0;
  if(owned_positionals){
    freeargs(owned_positionals, owned_count);
    free(owned_positionals);
  }
  sh_positionals = owned_positionals = values;
  sh_poscount = owned_count = count+1;
  return 0;
}

static int
builtin_run(enum builtin which, char **args, int argc)
{
  const char *target;
  char mask[5], previous[512];
  uint n;
  int i, status = 0;

  switch(which){
  case BI_CD:
    if(argc > 2)
      return problem("usage: cd [directory]");
    target = argc == 2 ? args[1] : lookvar("HOME");
    if(argc == 2 && !strcmp(args[1], "-")){
      target = lookvar("OLDPWD");
      if(!target)
        return problem("OLDPWD is not set");
    }
    i = getcwd(previous, sizeof(previous));
    if(chdir(target ? target : "/") < 0){
      printf(2, "pksh: cannot cd to %s\n", target ? target : "/");
      return 1;
    }
    sh_chdir();
    if(i >= 0 && setvar("OLDPWD", previous, 1) < 0)
      return problem("cannot set OLDPWD");
    if(argc == 2 && !strcmp(args[1], "-")){
      target = lookvar("PWD");
      if(target)
        printf(1, "%s\n", target);
    }
    break;
  case BI_UMASK:
    if(argc == 1){
      formatmode(umask(-1), mask);
      printf(1, "%s\n", mask);
    } else if(argc != 2 || parsemode(args[1], &n) < 0 || n > M_PERM || umask(n) < 0){
      return problem("usage: umask [octal-mask]");
    }
    break;
  case BI_EXPORT:
  case BI_UNSET:
    if(argc == 1 && which == BI_EXPORT)
      showvars(1);
    for(i = 1; i < argc; i++)
      if((which == BI_EXPORT ? set_export(args[i]) : unsetvar(args[i])) < 0)
        status = problem("invalid variable name or assignment");
    break;
  case BI_READ:
    if(argc == 3 && !strcmp(args[1], "-r"))
      return readvar(args[2], 1);
    if(argc != 2)
      return problem("usage: read [-r] name");
    return readvar(args[1], 0);
  case BI_EXEC:
    if(argc == 1)
      return 0;
    status = execute(args + 1);
    if(!sh_interactive)
      exitstatus(status);
    return status;
  case BI_SHIFT:
    n = 1;
    if(argc > 2 || (argc == 2 && parseuint(args[1], &n) < 0) ||
       n > (uint)(sh_poscount-1))
      return problem("shift count exceeds positional arguments");
    if(owned_positionals)
      for(i = 1; i <= (int)n; i++)
        free(sh_positionals[i]);
    for(i = 1; i+n < (uint)sh_poscount; i++)
      sh_positionals[i] = sh_positionals[i+n];
    sh_poscount -= n;
    if(owned_positionals){
      owned_count = sh_poscount;
      sh_positionals[sh_poscount] = 0;
    }
    break;
  case BI_SET:
    if(argc == 2 && (!strcmp(args[1], "-f") || !strcmp(args[1], "+f"))){
      sh_noglob = args[1][0] == '-';
      return 0;
    }
    if(argc > 1 && !strcmp(args[1], "--"))
      return set_positionals(args+2, argc-2) < 0 ? problem("cannot set positional arguments") : 0;
    if(argc != 1)
      return problem("usage: set [-f | +f | -- argument ...]");
    showvars(0);
    break;
  case BI_EXIT:
    n = sh_status;
    if(argc > 2 || (argc == 2 && parseuint(args[1], &n) < 0))
      return problem("usage: exit [status]");
    exitstatus(n & 255);
  case BI_JOBS:
    if(argc != 1)
      return problem("jobs takes no arguments");
    report_jobs(1);
    break;
  case BI_FG:
  case BI_BG:
  case BI_WAIT:
    return job_command(args[0], args, argc);
  case BI_BREAK:
  case BI_CONTINUE:
    if(!loopdepth || argc != 1)
      return problem("break and continue require a loop and take no arguments");
    flow = which == BI_BREAK ? FLOW_BREAK : FLOW_CONTINUE;
    break;
  default:
    break;
  }
  return status;
}

static int
arguments(struct word *word, char **out, int count)
{
  int used = 0, n;

  for(; word; word = word->next){
    n = expand_args(word->raw, out + used, count - used);
    if(n < 0){
      freeargs(out, used);
      return -1;
    }
    used += n;
  }
  out[used] = 0;
  return used;
}

static int
simple_run(struct command *c, struct word *arg, char **argv, int argc, int directly)
{
  struct word *w;
  struct savedfd saved[3] = {{-2, 0}, {-2, 0}, {-2, 0}};
  enum builtin which = argc ? builtin(argv[0]) : BI_NONE;
  int permanent = which == BI_EXEC && argc == 1;
  int status;

  status = redirect(c->redirs, directly ? 0 : saved);
  if(status)
    goto done;
  for(w = c->words; w != arg; w = w->next){
    if(assignvar(w->raw, argc != 0) < 0){
      status = problem("invalid assignment");
      goto done;
    }
  }
  if(which)
    status = builtin_run(which, argv, argc);
  else if(argc)
    status = execute(argv);
  else if(sh_substatus >= 0)
    status = sh_substatus;

done:
  if(!directly){
    if(permanent && !status){
      int i;
      for(i = 0; i < 3; i++)
        if(saved[i].fd >= 0)
          close(saved[i].fd);
    } else if(restore(saved)){
      status = 1;
    }
  }
  return status;
}

static int
simple(struct command *c, int directly)
{
  struct word *arg;
  char *argv[SH_ARGV+1];
  int argc, status;
  enum builtin which;

  sh_substatus = -1;
  for(arg = c->words; arg && assignment(arg->raw); arg = arg->next)
    ;
  argc = arguments(arg, argv, SH_ARGV);
  if(argc < 0)
    return problem("could not expand arguments or too many arguments");
  which = argc ? builtin(argv[0]) : BI_NONE;
  if(argc && !directly && which != BI_EXEC && (!which || arg != c->words))
    status = launch_prepared(c, 0, arg, argv, argc);
  else
    status = simple_run(c, arg, argv, argc, directly);
  freeargs(argv, argc);
  return status;
}

static int
runpipe(struct command *c)
{
  int p[2], left, right, status = 1;

  if(pipe(p) < 0)
    return problem("pipe failed");
  left = fork();
  if(left == 0){
    close(p[0]);
    if(dup2(p[1], 1) < 0)
      exitstatus(1);
    if(p[1] != 1)
      close(p[1]);
    exitstatus(worker(c->a));
  }
  if(left < 0){
    close(p[0]);
    close(p[1]);
    return problem("fork failed");
  }
  right = fork();
  if(right == 0){
    close(p[1]);
    if(dup2(p[0], 0) < 0)
      exitstatus(1);
    if(p[0] != 0)
      close(p[0]);
    exitstatus(worker(c->b));
  }
  close(p[0]);
  close(p[1]);
  if(right < 0){
    send_signal(left, SIGKILL);
    problem("fork failed");
  } else
    status = child_status(right);
  child_status(left);
  return status;
}

static int
worker(struct command *c)
{
  if(c->type == SIMPLE)
    return simple(c, 1);
  if(c->type == PIPE)
    return runpipe(c);
  if(c->type == GROUP){
    if(redirect(c->redirs, 0))
      return 1;
    return evaluate(c->a);
  }
  return eval(c);
}

static int
for_loop(struct command *c)
{
  char *items[SH_ARGV+1];
  int n, i, status = 0;

  n = arguments(c->words, items, SH_ARGV);
  if(n < 0)
    return problem("could not expand for list or too many items");
  loopdepth++;
  for(i = 0; i < n && !sh_interrupted; i++){
    if(setvar(c->name, items[i], 0) < 0){
      status = problem("could not set loop variable");
      break;
    }
    status = evaluate(c->a);
    if(flow == FLOW_BREAK)
      break;
    flow = FLOW_NONE;
  }
  loopdepth--;
  flow = FLOW_NONE;
  freeargs(items, n);
  return status;
}

static int
while_loop(struct command *c)
{
  int condition, status = 0;

  loopdepth++;
  while(!sh_interrupted){
    condition = evaluate(c->a);
    if(flow == FLOW_BREAK)
      break;
    if(flow == FLOW_CONTINUE){
      flow = FLOW_NONE;
      continue;
    }
    if((condition == 0) != (c->type == WHILE) || sh_interrupted)
      break;
    status = evaluate(c->b);
    if(flow == FLOW_BREAK)
      break;
    flow = FLOW_NONE;
  }
  loopdepth--;
  flow = FLOW_NONE;
  return status;
}

static int
evalbody(struct command *c)
{
  int status;

  switch(c->type){
  case SIMPLE:
    return simple(c, 0);
  case GROUP:
  case PIPE:
    return launch(c, 0);
  case BACK:
    return launch(c->a, 1);
  case NOT:
    status = eval(c->a);
    return sh_interrupted ? 130 : status == 0;
  case AND:
  case OR:
    status = sh_status = eval(c->a);
    if(!flow && !sh_interrupted && ((status == 0) == (c->type == AND)))
      return eval(c->b);
    return status;
  case IF:
    status = evaluate(c->a);
    if(flow || sh_interrupted)
      return status;
    return evaluate(status == 0 ? c->b : c->c);
  case FOR:
    return for_loop(c);
  case WHILE:
  case UNTIL:
    return while_loop(c);
  }
  return 1;
}

static int
eval(struct command *c)
{
  struct savedfd saved[3] = {{-2, 0}, {-2, 0}, {-2, 0}};
  int status;

  if(!c->redirs || c->type == SIMPLE || c->type == GROUP)
    return evalbody(c);
  status = redirect(c->redirs, saved);
  if(!status)
    status = evalbody(c);
  if(restore(saved))
    status = 1;
  return status;
}

int
evaluate(struct command *head)
{
  int status = 0;

  for(; head && !flow && !sh_interrupted; head = head->next){
    status = eval(head);
    sh_status = status;
  }
  return sh_interrupted ? 130 : status;
}

/* read before waiting so a child can fill the pipe without deadlocking */
int
sh_capture(const char *text, uint length, char *out, int cap)
{
  char *script, buf[256], marker;
  int p[2], pid, n, i, used = 0, trailing = 0, bad = 0, status;
  struct command *head;
  const char *message;

  if(subdepth >= SH_SUBDEPTH || length > 256*1024 || cap < 1 ||
     !(script = malloc(length+1)))
    return -1;
  memmove(script, text, length);
  script[length] = 0;
  if(pipe(p) < 0){
    free(script);
    return -1;
  }
  pid = fork();
  if(pid == 0){
    close(p[0]);
    if(dup2(p[1], 1) < 0)
      exitstatus(1);
    if(p[1] != 1)
      close(p[1]);
    reset_worker();
    signal(SIGINT, SIG_DFL);
    subdepth++;
    discard_parse();
    if(parse(script, &head, &message)){
      printf(2, "pksh: substitution: %s\n", message);
      exitstatus(2);
    }
    /* prefix the stream only after parsing and descriptor setup succeed */
    if(write(1, "\001", 1) != 1)
      exitstatus(1);
    exitstatus(evaluate(head));
  }
  free(script);
  close(p[1]);
  if(pid < 0){
    close(p[0]);
    return -1;
  }
  do {
    n = read(p[0], &marker, 1);
  } while(n == -P9_EINTR && !sh_interrupted);
  if(n != 1 || marker != 1)
    bad = 1;
  while(!bad){
    n = read(p[0], buf, sizeof(buf));
    if(n == -P9_EINTR && !sh_interrupted)
      continue;
    if(n <= 0)
      break;
    for(i = 0; i < n; i++){
      if(buf[i] == '\n'){
        if(trailing < cap)
          trailing++;
      } else if(!buf[i] || trailing >= cap-used-1){
        bad = 1;
        break;
      } else {
        while(trailing){
          out[used++] = '\n';
          trailing--;
        }
        out[used++] = buf[i];
      }
    }
    if(bad)
      break;
  }
  close(p[0]);
  if(n < 0 || sh_interrupted)
    bad = 1;
  if(bad)
    send_signal(pid, SIGKILL);
  do {
    status = waitpid(pid, &n, 0);
  } while(status == -P9_EINTR);
  if(bad || sh_interrupted || status != pid)
    return -1;
  out[used] = 0;
  return statuscode(n);
}
