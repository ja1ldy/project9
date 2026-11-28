/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
static void
sequence(int c, int *params, int count, int private)
{
  int a = params[0], n = a ? a : 1;
  int b = count > 1 && params[1] ? params[1] : 1;
  int i;

  if(private){
    if(c == 'h' || c == 'l'){
      for(i = 0; i < count; i++){
        if(params[i] == 25)
          displayctl(SCREEN_CURSOR, c == 'h', 0);
        else if(params[i] == 7)
          displayctl(SCREEN_WRAP, c == 'h', 0);
      }
    }
    return;
  }
  switch(c){
  case 'A': displayctl(SCREEN_MOVE, 0, -n); break;
  case 'B': displayctl(SCREEN_MOVE, 0, n); break;
  case 'C': displayctl(SCREEN_MOVE, n, 0); break;
  case 'D': displayctl(SCREEN_MOVE, -n, 0); break;
  case 'E': case 'F':
    displayctl(SCREEN_MOVE, 0, c == 'E' ? n : -n);
    displayctl(SCREEN_SET, 0, -1);
    break;
  case 'G': displayctl(SCREEN_SET, n-1, -1); break;
  case 'd': displayctl(SCREEN_SET, -1, n-1); break;
  case 'H': case 'f': displayctl(SCREEN_SET, b-1, n-1); break;
  case 'J': displayctl(SCREEN_DISPLAY, a, 0); break;
  case 'K': displayctl(SCREEN_LINE, a, 0); break;
  case 'X': displayctl(SCREEN_ERASE, n, 0); break;
  case 'L': displayctl(SCREEN_INSERT_LINES, n, 0); break;
  case 'M': displayctl(SCREEN_DELETE_LINES, n, 0); break;
  case 's': displayctl(SCREEN_SAVE, 0, 0); break;
  case 'u': displayctl(SCREEN_RESTORE, 0, 0); break;
  case 'm':
    for(i = 0; i < count; i++){
      // skip extended color arguments rather than treating them as standalone styles
      if(params[i] == 38 || params[i] == 48){
        if(i+1 < count && params[i+1] == 5)
          i += 2;
        else if(i+1 < count && params[i+1] == 2)
          i += 4;
        else
          i++;
      } else {
        style(params[i]);
      }
    }
    break;
  }
}

// keep escape parsing local while the serial terminal gets the original bytes
static void
displayputc(int c)
{
  static int state, params[16], count, skip, private;

  // ignore character set designators
  if(state == 5){
    state = 0;
    if(c != 0x1b)
      return;
  }
  // swallow terminal strings until bell or the string terminator
  if((state == 3 || state == 4) && c != 0x0c){
    if(c == 7 || c == 0x18 || c == 0x1a || (state == 4 && c == 0x5c))
      state = 0;
    else
      state = c == 0x1b ? 4 : 3;
    return;
  }
  if(c == 0x1b){
    state = 1;
    return;
  }
  if(c == 0x0c)
    state = 0;
  if(state == 1){
    state = 0;
    if(c == '['){
      state = 2;
      count = 1;
      params[0] = 0;
      skip = private = 0;
      return;
    }
    if(c == ']' || c == 'P' || c == '_' || c == '^'){
      state = 3;
      return;
    }
    if(c == '(' || c == ')' || c == '*' || c == '+' || c == '#' || c == '%'){
      state = 5;
      return;
    }
    if(c == '7' || c == '8'){
      displayctl(c == '7' ? SCREEN_SAVE : SCREEN_RESTORE, 0, 0);
      return;
    }
    if(c == 'c'){
      style(0);
      displayctl(SCREEN_CURSOR, 1, 0);
      displayctl(SCREEN_WRAP, 1, 0);
      c = 0x0c;
    } else {
      return;
    }
  } else if(state == 2){
    if(c >= '0' && c <= '9'){
      if(params[count-1] < 1000)
        params[count-1] = params[count-1] * 10 + c - '0';
      return;
    }
    if(c == ';'){
      if(count < NELEM(params))
        params[count++] = 0;
      else
        skip = 1;
      return;
    }
    if(c == '?' && count == 1 && params[0] == 0 && !private){
      private = 1;
      return;
    }
    if(c == 0x18 || c == 0x1a){
      state = 0;
      return;
    }
    if(c < '@' || c > '~'){
      skip = 1;
      return;
    }
    state = 0;
    if(!skip)
      sequence(c, params, count, private);
    return;
  }

  // a literal backspace moves without erasing
  if(c == 8){
    displayctl(SCREEN_MOVE, -1, 0);
    return;
  }
  if(c == 7 || c == 0x0e || c == 0x0f || c == 0x7f ||
     (c < 32 && c != 9 && c != 10 && c != 13 && c != 12))
    return;
  if(fbactive())
    fbputc(c);
  else
    cgaputc(c);
}
