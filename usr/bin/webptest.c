/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <string.h>
#include <webp/decode.h>
#include <webp/encode.h>
#include <webp/demux.h>

int main(void)
{
  static const unsigned char rgb[]={255,0,0, 0,255,0, 0,0,255, 20,30,40};
  unsigned char *data=0, *out;
  int w=0,h=0;
  size_t n=WebPEncodeLosslessRGB(rgb,2,2,6,&data);
  if(!n || !WebPGetInfo(data,n,&w,&h) || w!=2 || h!=2) return 1;
  WebPData input={data,n};
  WebPDemuxer *demux=WebPDemux(&input);
  if(!demux || WebPDemuxGetI(demux,WEBP_FF_FRAME_COUNT)!=1) return 1;
  WebPDemuxDelete(demux);
  out=WebPDecodeRGB(data,n,&w,&h);
  if(!out || w!=2 || h!=2 || memcmp(out,rgb,sizeof rgb)) return 1;
  WebPFree(out);
  if(WebPGetInfo(data,3,&w,&h)) return 1;
  WebPFree(data);
  puts("libwebp: lossless RGB round trip, demux and truncated input rejection passed");
  return 0;
}
