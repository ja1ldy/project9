/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <curses.h>
#include <stdio.h>
#include <stdlib.h>

int
main(void)
{
  WINDOW *w=initscr();
  if(!w)return 1;
  if(cbreak()==ERR || noecho()==ERR || keypad(w,TRUE)==ERR){
    endwin();fprintf(stderr,"cursestest: cannot configure terminal\n");return 1;
  }
  int x=1,y=5,ch,colors=has_colors() && start_color()==OK;
  if(colors)init_pair(1,COLOR_WHITE,COLOR_BLUE);
  for(;;){
    erase();
    if(colors)attron(COLOR_PAIR(1));
    mvprintw(0,0,"OpenBSD curses: %s",curses_version());
    if(colors)attroff(COLOR_PAIR(1));
    mvprintw(2,0,"arrows move the marker   q exits");
    if(LINES<6 || COLS<2){endwin();fprintf(stderr,"cursestest: terminal too small\n");return 1;}
    if(y>=LINES)y=LINES-1;
    if(x>=COLS)x=COLS-1;
    mvaddch(y,x,'@');
    refresh();
    ch=getch();
    if(ch=='q' || ch==ERR)break;
    if(ch==KEY_LEFT && x>0)x--;
    if(ch==KEY_RIGHT && x<COLS-1)x++;
    if(ch==KEY_UP && y>4)y--;
    if(ch==KEY_DOWN && y<LINES-1)y++;
  }
  int r=endwin();
  return ch==ERR || r==ERR;
}
