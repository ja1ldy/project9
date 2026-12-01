#ifndef P9_XLIB_RGB_H
#define P9_XLIB_RGB_H

static int p9_parse_rgb(const char *spec, XColor *color)
{
    unsigned short channels[3];
    int i;
    if (!spec || !color || strncmp(spec, "rgb:", 4) != 0)
        return 0;
    spec += 4;
    for (i = 0; i < 3; i++) {
        unsigned value = 0, max;
        int digits = 0;
        while (*spec && *spec != '/') {
            unsigned digit;
            if (*spec >= '0' && *spec <= '9') digit = *spec - '0';
            else if (*spec >= 'a' && *spec <= 'f') digit = *spec - 'a' + 10;
            else if (*spec >= 'A' && *spec <= 'F') digit = *spec - 'A' + 10;
            else return 0;
            if (++digits > 4) return 0;
            value = (value << 4) | digit;
            spec++;
        }
        if (!digits || *spec != (i == 2 ? '\0' : '/')) return 0;
        max = (1U << (digits * 4)) - 1;
        channels[i] = (unsigned short)(value * 65535U / max);
        if (i != 2) spec++;
    }
    color->red = channels[0];
    color->green = channels[1];
    color->blue = channels[2];
    color->flags = DoRed | DoGreen | DoBlue;
    return 1;
}
#endif
