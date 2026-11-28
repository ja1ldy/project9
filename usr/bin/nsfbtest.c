/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <libnsfb.h>
#include <libnsfb_plot.h>
#include <libnsfb_event.h>

int main(void)
{
    nsfb_t *fb = nsfb_new(NSFB_SURFACE_X);
    nsfb_bbox_t box = {0,0,320,200};
    nsfb_event_t e;
    unsigned int c = 0;
    const nsfb_colour_t colors[] = {0xff995533,0xff335599,0xff559933};
    if (!fb || nsfb_set_geometry(fb,320,200,NSFB_FMT_XRGB8888) || nsfb_init(fb)) {
        if (fb) nsfb_free(fb);
        puts("nsfbtest: cannot open X11 surface");
        return 1;
    }
    puts("nsfbtest: arrow keys change color, q closes the test window");
    nsfb_plot_clg(fb,colors[c]);
    nsfb_update(fb,&box);
    for (;;) {
        while (!nsfb_event(fb,&e,100)) {}
        if (e.type == NSFB_EVENT_CONTROL && e.value.controlcode == NSFB_CONTROL_QUIT) break;
        if (e.type == NSFB_EVENT_KEY_DOWN) {
            if (e.value.keycode == NSFB_KEY_q || e.value.keycode == NSFB_KEY_ESCAPE) break;
            if (e.value.keycode >= NSFB_KEY_UP && e.value.keycode <= NSFB_KEY_LEFT) {
                c = (c+1)%3;
                nsfb_plot_clg(fb,colors[c]);
                nsfb_update(fb,&box);
            }
        }
    }
    nsfb_free(fb);
    return 0;
}
