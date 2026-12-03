/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "gm45.h"

#define ENABLE (1U << 31)
#define PIPE_RUNNING (1U << 30)
#define PIPE_STEP 0x1000U
#define PIPE_CONFIG 0x70008U
#define PIPE_SOURCE 0x6001cU
#define PIPE_FRAME 0x70040U
#define PLANE_CONTROL 0x70180U
#define PLANE_OFFSET 0x70184U
#define PLANE_STRIDE 0x70188U
#define PLANE_SURFACE 0x7019cU
#define PLANE_LIVE 0x701acU
#define LVDS 0x61180U
#define PFIT 0x61230U
#define PP_STATUS 0x61200U
#define PP_CONTROL 0x61204U
#define PWM_CONTROL2 0x61250U
#define PWM_DUTY 0x61254U
#define PLL_A 0x6014U
#define POWER_ON 1U

/* leave a guard page and never replace a firmware gtt entry */
int
gm45gttspace(const volatile uint *gtt, uint entries, uint first, uint count)
{
  if(!count || entries > 131072U || first > entries || count > entries-first)
    return -1;
  uint run = 0;
  for(uint i = entries; i > first; ){
    i--;
    run = gtt[i] == 0 ? run + 1 : 0;
    if(run >= count && !(i & 31U))
      return i;
  }
  return -1;
}

static uint
rd(const struct gm45io *io, uint reg)
{
  return io->read(io->cookie, reg);
}

static void
wr(const struct gm45io *io, uint reg, uint value)
{
  io->write(io->cookie, reg, value);
  (void)rd(io, reg);
}

static int
waitreg(const struct gm45io *io, uint reg, uint mask, uint want, uint ms)
{
  for(uint i = 0; i <= ms; i++){
    uint value = rd(io, reg);
    if(value == ~0U)
      return -1;
    if((value & mask) == want)
      return 0;
    if(i != ms)
      io->delay(1000);
  }
  return -1;
}

static int
waitframe(const struct gm45io *io, uint reg)
{
  uint old = rd(io, reg);
  if(old == ~0U)
    return -1;
  for(uint i = 0; i < 100; i++){
    uint now;
    io->delay(1000);
    now = rd(io, reg);
    if(now == ~0U)
      return -1;
    if(now != old)
      return 0;
  }
  return -1;
}

/* the caller owns the scanout pages and has validated the single lvds pipe */
int
gm45modecheck(const struct gm45io *io, const struct gm45mode *m)
{
  if(m->pipe > 1 || m->plane > 1)
    return -1;
  uint p = m->pipe * PIPE_STEP, d = m->plane * PIPE_STEP;
  return rd(io, PIPE_CONFIG+p) == m->config &&
    rd(io, PIPE_SOURCE+p) == m->source &&
    rd(io, PLANE_CONTROL+d) == m->control &&
    rd(io, PLANE_OFFSET+d) == 0 &&
    rd(io, PLANE_STRIDE+d) == m->stride &&
    rd(io, PLANE_SURFACE+d) == m->surface &&
    rd(io, PLANE_LIVE+d) == m->surface &&
    rd(io, PFIT) == m->fitter && rd(io, LVDS) == m->lvds &&
    rd(io, PLL_A+m->pipe*4) == m->pll &&
    rd(io, PP_CONTROL) == m->power && rd(io, PWM_CONTROL2) == m->pwm &&
    rd(io, PWM_DUTY) == m->duty &&
    (rd(io, PP_STATUS) & 0xf0000000U) == 0xc0000000U ? 0 : -1;
}

/* cycle the firmware panel sequencer rather than unlock protected timings */
int
gm45modeapply(const struct gm45io *io, const struct gm45mode *m, uint other_surface)
{
  uint p, d, cfg, ctl, pll, frame, surface;

  if(m->pipe > 1 || m->plane > 1)
    return -1;
  p = m->pipe * PIPE_STEP;
  d = m->plane * PIPE_STEP;
  cfg = PIPE_CONFIG+p;
  ctl = PLANE_CONTROL+d;
  pll = PLL_A+m->pipe*4;
  frame = PIPE_FRAME+p;

  surface = rd(io, PLANE_SURFACE+d);
  if(surface != m->surface && surface != other_surface)
    return -1;
  wr(io, PWM_CONTROL2, m->pwm & ~ENABLE);
  if(rd(io, PWM_CONTROL2) != (m->pwm & ~ENABLE))
    return -1;
  wr(io, PP_CONTROL, m->power & ~POWER_ON);
  if(waitreg(io, PP_STATUS, 0xb0000000U, 0, 5000) < 0)
    return -1;
  wr(io, LVDS, m->lvds & ~ENABLE);
  if(rd(io, LVDS) != (m->lvds & ~ENABLE))
    return -1;
  wr(io, ctl, m->control & ~ENABLE);
  wr(io, PLANE_SURFACE+d, surface);
  if(rd(io, ctl) != (m->control & ~ENABLE))
    return -1;
  if((rd(io, cfg) & PIPE_RUNNING) && waitframe(io, frame) < 0)
    return -1;
  wr(io, cfg, m->config & ~(ENABLE | PIPE_RUNNING));
  if(waitreg(io, cfg, ENABLE | PIPE_RUNNING, 0, 100) < 0)
    return -1;
  wr(io, pll, m->pll & ~ENABLE);
  if(rd(io, pll) != (m->pll & ~ENABLE))
    return -1;
  io->delay(200);

  wr(io, PIPE_SOURCE+p, m->source);
  wr(io, PFIT, m->fitter);
  /* the lvds port must be configured before starting its pll */
  wr(io, LVDS, m->lvds);
  if(rd(io, LVDS) != m->lvds || rd(io, PFIT) != m->fitter)
    return -1;
  wr(io, pll, m->pll);
  io->delay(200);
  wr(io, pll, m->pll);
  io->delay(200);
  if(rd(io, pll) != m->pll)
    return -1;
  wr(io, cfg, m->config & ~PIPE_RUNNING);
  if(waitreg(io, cfg, ENABLE | PIPE_RUNNING, ENABLE | PIPE_RUNNING, 100) < 0 ||
     waitframe(io, frame) < 0 || rd(io, PIPE_SOURCE+p) != m->source)
    return -1;
  wr(io, PLANE_OFFSET+d, 0);
  wr(io, PLANE_STRIDE+d, m->stride);
  wr(io, ctl, m->control);
  wr(io, PLANE_SURFACE+d, m->surface);
  if(waitframe(io, frame) < 0 || waitreg(io, PLANE_LIVE+d, ~0U, m->surface, 100) < 0)
    return -1;
  wr(io, PP_CONTROL, m->power);
  if(waitreg(io, PP_STATUS, 0xf0000000U, 0xc0000000U, 5000) < 0)
    return -1;
  wr(io, PWM_CONTROL2, m->pwm);
  return gm45modecheck(io, m);
}
