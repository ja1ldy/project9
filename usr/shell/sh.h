/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#ifndef PROJECT9_SH_H
#define PROJECT9_SH_H

#include "types.h"
#include "param.h"

#define SH_ARGV MAXARG
#define SH_WORD 2047
#define SH_INPUT 4096
#define SH_SUBDEPTH 8

enum node { SIMPLE, GROUP, PIPE, AND, OR, BACK, IF, WHILE, UNTIL, FOR, NOT };
enum redir_kind { READ_FILE, WRITE_FILE, APPEND_FILE, DUP_FD };

struct word {
  char *raw;
  struct word *next;
};

struct redirect {
  int fd, kind;
  char *word;
  struct redirect *next;
};

struct command {
  enum node type;
  struct command *next;
  struct command *a, *b, *c;
  struct word *words;
  struct redirect *redirs;
  char *name;
};

extern int sh_interactive;
extern volatile int sh_interrupted;
extern int sh_status;
extern int sh_substatus;
extern int sh_lastjob;
extern int sh_pid;
extern int sh_noglob;
extern char **sh_positionals;
extern int sh_poscount;

int parse(const char *, struct command **, const char **);
const char *sh_subend(const char *, int);
int sh_capture(const char *, uint, char *, int);
int sh_glob(const char *, const uchar *, int, char **, int);
int sh_complete(const char *, int, char *, int);
const char *sh_builtin_name(int);
void discard_parse(void);

int assignment(const char *);
int setvar(const char *, const char *, int);
int assignvar(const char *, int);
int unsetvar(const char *);
const char *lookvar(const char *);
void showvars(int);
int initvars(void);
int makeenv(char **);
void freeenv(char **, int);
char *expand_word(const char *);
int expand_args(char *, char **, int);
void freeargs(char **, int);

int evaluate(struct command *);
void report_jobs(int);
int sh_prompt(char *, int, int);
int pksh_readline(char *, int, int);
void sh_chdir(void);
int pksh_history_add(const char *);
void pksh_history_init(void);
void pksh_history_save(const char *);

#endif
