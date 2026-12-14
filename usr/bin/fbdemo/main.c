/* SPDX-License-Identifier: ISC */
#include <p9display.h>
#include <sys/mman.h>
#include <stdio.h>
static uint32_t color(unsigned x,unsigned y,unsigned w,unsigned h){return ((x*255u/w)<<16)|((y*255u/h)<<8)|0x40;}
static int paint(const struct p9_fbinfo *i,uint32_t *p,unsigned first,unsigned last,int cx,int cy){
    for(unsigned y=first;y<last;++y){
        for(unsigned x=0;x<i->width;){unsigned n=i->width-x;if(n>1024)n=1024;
            for(unsigned j=0;j<n;++j){int dx=(int)(x+j)-cx,dy=(int)y-cy;unsigned cross=(dx>=-8&&dx<=8&&dy>=-1&&dy<=1)||(dy>=-8&&dy<=8&&dx>=-1&&dx<=1);p[j]=cross?0xffffff:color(x+j,y,i->width,i->height);}
            if(p9_fb_span((uint64_t)y*i->width+x,p,n)!=(ssize_t)n)return 0;
            x+=n;
        }
    }return 1;
}
int shell_main(int argc,char **argv,char **envp){
    (void)argc;(void)argv;(void)envp;struct p9_fbinfo i;
    if(p9_fb_info(&i)<0){puts("fbdemo: no framebuffer");return 1;}
    uint32_t *p=mmap(0,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);
    if(p==MAP_FAILED)return 1;
    puts("fbdemo: press Escape or q in the QEMU display to exit");
    int mouse=p9_fb_claim();if(mouse<0){munmap(p,4096);return 1;}
    int x=(int)i.width/2,y=(int)i.height/2,ok=paint(&i,p,0,i.height,x,y);
    while(ok){struct p9_input e;int r=p9_input_poll(&e);if(r<0){ok=0;break;}
        if(!r){sched_yield();continue;}
        if(e.type==P9_INPUT_KEY && e.value && (e.code==1 || e.code==0x10))break;
        if(e.type==P9_INPUT_POINTER){int old=y;x+=e.dx;y+=e.dy;if(x<0)x=0;if(y<0)y=0;if(x>=(int)i.width)x=(int)i.width-1;if(y>=(int)i.height)y=(int)i.height-1;
            int a=(y<old?y:old)-8,b=(y>old?y:old)+9;if(a<0)a=0;if(b>(int)i.height)b=(int)i.height;ok=paint(&i,p,(unsigned)a,(unsigned)b,x,y);
        }
    }
    p9_fb_release();munmap(p,4096);puts(ok?"fbdemo: console restored":"fbdemo: display error");return !ok;
}
