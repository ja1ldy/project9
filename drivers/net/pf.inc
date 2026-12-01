/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

/* policy and datagram state use the ipv4 lock */
static struct pf_status pf = {
  .config = { .version = PF_VERSION, .enabled = 1 }
};

static int
pfvalid(const struct pf_config *c)
{
  if(c->version != PF_VERSION || c->enabled > 1 || c->count > PF_MAX_RULES)
    return 0;
  for(uint i=0; i<c->count; i++){
    const struct pf_rule *r=&c->rules[i];
    if((r->direction != PF_IN && r->direction != PF_OUT) || r->action > PF_PASS ||
       (r->protocol != PF_ANY && r->protocol != PF_TCP && r->protocol != PF_UDP && r->protocol != PF_ICMP) ||
       r->port > 65535 || (r->port && r->protocol != PF_TCP && r->protocol != PF_UDP))
      return 0;
  }
  return 1;
}

static void
pfclearudp(void)
{
  for(int i=0; i<NSOCK; i++){
    memset(net.sockets[i].states,0,sizeof net.sockets[i].states);
    net.sockets[i].dhcp_active=0;
  }
}

static void
pfexpire(void)
{
  for(int i=0;i<NSOCK;i++){
    struct udp *s=&net.sockets[i];
    if(!s->used)continue;
    if(s->dhcp_active && expired(ticks,s->dhcp_until))s->dhcp_active=0;
    for(int j=0;j<UDP_STATES;j++)
      if(s->states[j].port && expired(ticks,s->states[j].until))s->states[j].port=0;
  }
}

int
pfconfigure(int op, struct pf_status *status)
{
  if(op != PF_GET && (op != PF_SET || !pfvalid(&status->config)))
    return -P9_EINVAL;
  acquire(&net.lock);
  if(op == PF_SET){
    pf.config = status->config;
    memset(pf.config.rules+pf.config.count,0,
           (PF_MAX_RULES-pf.config.count)*sizeof(struct pf_rule));
    pfclearudp();
  }
  *status = pf;
  status->udp_states=0;
  for(int i=0; i<NSOCK; i++){
    struct udp *s=&net.sockets[i];
    if(s->used)
      for(int j=0; j<UDP_STATES; j++)
        if(s->states[j].port && !expired(ticks,s->states[j].until))
          status->udp_states++;
  }
  release(&net.lock);
  return 0;
}

static int
pfallow(uint direction, uint protocol, uint port)
{
  if(!pf.config.enabled)
    return 1;
  int pass=direction == PF_OUT;
  for(uint i=0; i<pf.config.count; i++){
    const struct pf_rule *r=&pf.config.rules[i];
    if(r->direction == direction && (!r->protocol || r->protocol == protocol) &&
       (!r->port || r->port == port))
      pass=r->action == PF_PASS;
  }
  if(pass) pf.passed++; else pf.blocked++;
  return pass;
}

static int
pfdhcp(uint local, uint remote)
{
  /* only a privileged bind can own the dhcp client port */
  return local == 68 && remote == 67;
}

/* select a slot without committing state before successful transmission */
static struct udpstate *
pfudpslot(struct udp *s, uint remote, uint port)
{
  struct udpstate *free=0;
  for(int i=0; i<UDP_STATES; i++){
    struct udpstate *state=&s->states[i];
    if(state->port && !expired(ticks,state->until)){
      if(state->local == net.cfg.address && state->remote == remote && state->port == port)
        return state;
    } else if(!free)
      free=state;
  }
  return free;
}

static int
pfudpinput(struct udp *s, uint src, uint dst, uint sport)
{
  if(!pf.config.enabled || (pfdhcp(s->port,sport) && s->dhcp_active &&
                            !expired(ticks,s->dhcp_until)))
    return 1;
  for(int i=0; i<UDP_STATES; i++){
    struct udpstate *state=&s->states[i];
    if(state->port == sport && state->remote == src && state->local == dst &&
       !expired(ticks,state->until))
      return 1;
  }
  return pfallow(PF_IN,PF_UDP,s->port);
}
