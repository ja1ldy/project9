/* SPDX-License-Identifier: ISC */
#include <curses.h>
#include <stdio.h>
#include <stdlib.h>
int main(void){
    SCREEN *s=newterm("vt100",stdout,stdin);
    if(!s){puts("cursesguest: newterm failed");return 1;}
    int ok=cbreak()!=ERR&&noecho()!=ERR&&keypad(stdscr,TRUE)!=ERR;
    if(ok)ok=move(1,2)!=ERR&&addstr("project9 libcurses")!=ERR&&refresh()!=ERR;
    if(ok)ok=ungetch('q')!=ERR&&getch()=='q';
    endwin();delscreen(s);
    puts(ok?"cursesguest: OpenBSD curses terminal rendering and input PASS":"cursesguest: curses test failed");return !ok;
}
