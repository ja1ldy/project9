/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jpeglib.h>

int main(void)
{
  struct jpeg_compress_struct c;
  struct jpeg_decompress_struct d;
  struct jpeg_error_mgr ce,de;
  unsigned char row[8], *data=0;
  unsigned long size=0;
  JSAMPROW rows[1]={row};
  memset(row,128,sizeof row);
  c.err=jpeg_std_error(&ce);
  jpeg_create_compress(&c);
  jpeg_mem_dest(&c,&data,&size);
  c.image_width=8; c.image_height=8;
  c.input_components=1; c.in_color_space=JCS_GRAYSCALE;
  jpeg_set_defaults(&c);
  jpeg_set_quality(&c,100,TRUE);
  jpeg_start_compress(&c,TRUE);
  while(c.next_scanline<c.image_height) jpeg_write_scanlines(&c,rows,1);
  jpeg_finish_compress(&c);
  jpeg_destroy_compress(&c);
  d.err=jpeg_std_error(&de);
  jpeg_create_decompress(&d);
  jpeg_mem_src(&d,data,size);
  if(jpeg_read_header(&d,TRUE)!=JPEG_HEADER_OK) return 1;
  d.out_color_space=JCS_GRAYSCALE;
  jpeg_start_decompress(&d);
  if(d.output_width!=8 || d.output_height!=8 || d.output_components!=1) return 1;
  while(d.output_scanline<d.output_height) {
    memset(row,0,sizeof row);
    if(jpeg_read_scanlines(&d,rows,1)!=1) return 1;
    for(unsigned i=0;i<sizeof row;i++) if(row[i]!=128) return 1;
  }
  jpeg_finish_decompress(&d);
  jpeg_destroy_decompress(&d);
  free(data);
  puts("libjpeg: grayscale compression and decoding passed");
  return 0;
}
