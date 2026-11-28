#include <stdio.h>
#include <unistd.h>
#include "wraster.h"

int main(void)
{
    RColor red = {255, 0, 0, 255}, pixel;
    RContextAttributes attrs = {0};
    RContext context = {0};
    RImage *image = RCreateImage(8, 8, 0);
    RImage *scaled = NULL, *loaded = NULL;
    char path[64];
    int result = 1;

    XColor parsed;
    if (!XParseColor(NULL, 0, "rgb:a6/a6/b6", &parsed) ||
        parsed.red != 0xa6a6 || parsed.green != 0xa6a6 || parsed.blue != 0xb6b6)
        return 1;
    RReleaseImage(NULL);
    if (RCloneImage(NULL) != NULL)
        return 1;
    snprintf(path, sizeof(path), "/tmp/wraster-%d.png", (int)getpid());
    context.attribs = &attrs;
    context.depth = 24;
    if (!image)
        goto done;
    RFillImage(image, &red);
    scaled = RScaleImage(image, 16, 16);
    if (!scaled || !RGetPixel(scaled, 8, 8, &pixel) || pixel.red != 255 || pixel.green || pixel.blue)
        goto done;
    if (!RSaveImage(scaled, path, "PNG"))
        goto done;
    loaded = RLoadImage(&context, path, 0);
    if (!loaded || loaded->width != 16 || loaded->height != 16 ||
        !RGetPixel(loaded, 8, 8, &pixel) || pixel.red != 255 || pixel.green || pixel.blue)
        goto done;
    result = 0;
done:
    if (loaded)
        RReleaseImage(loaded);
    if (scaled)
        RReleaseImage(scaled);
    if (image)
        RReleaseImage(image);
    RShutdown();
    unlink(path);
    puts(result ? "wraster test failed" : "wraster test passed");
    return result;
}
