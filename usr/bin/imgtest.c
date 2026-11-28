/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <string.h>
#include <zlib.h>
#include <png.h>

int main(void)
{
  static const unsigned char pixels[] = {
    255,0,0,255, 0,255,0,128, 0,0,255,255, 10,20,30,0
  };
  static const unsigned char text[] = "Project9 zlib and PNG test";
  unsigned char compressed[128], plain[128], image[1024], decoded[sizeof pixels];
  unsigned long clen = sizeof compressed, plen = sizeof plain;
  png_alloc_size_t len = sizeof image;
  png_image w, r;
  if (compress2(compressed,&clen,text,sizeof text,Z_BEST_COMPRESSION)!=Z_OK ||
      uncompress(plain,&plen,compressed,clen)!=Z_OK ||
      plen!=sizeof text || memcmp(plain,text,plen)) {
    fprintf(stderr,"zlib round trip failed\n"); return 1;
  }
  printf("zlib %s: compression round trip passed\n",zlibVersion());
  memset(&w,0,sizeof w); w.version=PNG_IMAGE_VERSION;
  w.width=2; w.height=2; w.format=PNG_FORMAT_RGBA;
  if (!png_image_write_to_memory(&w,image,&len,0,pixels,0,0)) {
    fprintf(stderr,"PNG encode: %s\n",w.message); png_image_free(&w); return 1;
  }
  png_image_free(&w);
  memset(&r,0,sizeof r); r.version=PNG_IMAGE_VERSION;
  if (!png_image_begin_read_from_memory(&r,image,len)) {
    fprintf(stderr,"PNG open: %s\n",r.message); png_image_free(&r); return 1;
  }
  r.format=PNG_FORMAT_RGBA;
  if (r.width!=2 || r.height!=2 || !png_image_finish_read(&r,0,decoded,0,0) ||
      memcmp(decoded,pixels,sizeof pixels)) {
    fprintf(stderr,"PNG decode: %s\n",r.message); png_image_free(&r); return 1;
  }
  png_image_free(&r);
  memset(&r,0,sizeof r); r.version=PNG_IMAGE_VERSION;
  if (png_image_begin_read_from_memory(&r,image,4)) {
    fprintf(stderr,"PNG accepted truncated signature\n"); png_image_free(&r); return 1;
  }
  png_image_free(&r);
  printf("libpng %s: RGBA round trip and truncated input rejection passed\n",PNG_LIBPNG_VER_STRING);
  return 0;
}
