/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#ifndef PROJECT9_GM45_H
#define PROJECT9_GM45_H

struct pci_device;
struct fbscanout;
struct fbpanel;
struct fbedid;

/* register operations for bounded boot transactions */
struct gm45io {
  void *cookie;
  unsigned int (*read)(void *, unsigned int);
  void (*write)(void *, unsigned int, unsigned int);
  void (*delay)(unsigned int);
};
int gm45readedid(const struct gm45io *, struct fbedid *);
int gm45edidvalid(const struct fbedid *);
int gm45getpanel(struct fbpanel *);
int gm45getedid(struct fbedid *);
int gm45brightness(unsigned int);
int gm45scanout(const struct pci_device *, unsigned int, unsigned int,
                unsigned int, unsigned int);
int gm45getscanout(struct fbscanout *);
#define GM45_NATIVE_STRIDE 5504U
#define GM45_NATIVE_BYTES (GM45_NATIVE_STRIDE * 768U)
#define GM45_NATIVE_PAGES (GM45_NATIVE_BYTES / 4096U + 1U)

struct gm45mode {
  unsigned int pipe, plane, source, stride, surface, fitter, control;
  unsigned int config, lvds, pll, power, pwm, duty;
};
int gm45modeapply(const struct gm45io *, const struct gm45mode *, unsigned int);
int gm45modecheck(const struct gm45io *, const struct gm45mode *);
int gm45gttspace(const volatile unsigned int *, unsigned int, unsigned int, unsigned int);
const char *gm45native(unsigned int, unsigned int *);
void gm45nativeinfo(void);
const char *fb_native(void);
void consolefbnative(void);
void fb_gm45(const struct pci_device *);

#endif
