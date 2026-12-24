/* Send random A8 glyphs through RENDER, read them back and compare. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xrender.h>
int main(int c,char**v){int rounds=c>1?atoi(v[1]):100;Display*d=XOpenDisplay(0);if(!d)return puts("no X"),1;int s=DefaultScreen(d);
Pixmap p=XCreatePixmap(d,DefaultRootWindow(d),1024,64,24);XRenderPictFormat*f=XRenderFindVisualFormat(d,DefaultVisual(d,s)),*a8=XRenderFindStandardFormat(d,PictStandardA8);
Picture dst=XRenderCreatePicture(d,p,f,0,0);XRenderColor bl={0,0,0,0xffff},wh={0xffff,0xffff,0xffff,0xffff};Picture src=XRenderCreateSolidFill(d,&bl);
long bad=0,tot=0,badrows=0,shown=0;srandom(time(0));struct timespec t0,t1;clock_gettime(CLOCK_MONOTONIC,&t0);long wbad[5]={0},wtot[5]={0};
for(int r=0;r<rounds;r++){GlyphSet gs=XRenderCreateGlyphSet(d,a8);unsigned char*bm[16];int W[16],H[16];char str[17]={0};XRenderFillRectangle(d,PictOpSrc,dst,&wh,0,0,1024,64);
for(int i=0;i<16;i++){int w=W[i]=1+random()%40,h=H[i]=1+random()%48,st=(w+3)&~3;bm[i]=calloc(st,h);for(int y=0;y<h;y++)for(int x=0;x<w;x++)bm[i][y*st+x]=(random()&1)?255:128+random()%128;Glyph g='A'+i;str[i]=g;XGlyphInfo gi={w,h,0,0,64,0};XRenderAddGlyphs(d,gs,&g,&gi,1,(char*)bm[i],st*h);}
XRenderCompositeString8(d,PictOpOver,src,dst,0,gs,0,0,0,0,str,16);XImage*im=XGetImage(d,p,0,0,1024,64,~0UL,ZPixmap);
for(int i=0;i<16;i++){int st=(W[i]+3)&~3,b=0,k=W[i]>32?4:(W[i]-1)/8;char rows[65]={0};for(int y=0;y<H[i];y++){int rb=0;for(int x=0;x<W[i];x++){int e=255-bm[i][y*st+x],g=XGetPixel(im,i*64+x,y)&255;if(abs(e-g)>2)rb++;}rows[y]=rb?(rb==W[i]?'#':'+'):'.';b+=!!rb;}tot++;wtot[k]++;if(b){bad++;wbad[k]++;badrows+=b;if(shown++<8)printf("round %d glyph %d %dx%d rows %s\n",r,i,W[i],H[i],rows);}free(bm[i]);}
XDestroyImage(im);XRenderFreeGlyphSet(d,gs);}
clock_gettime(CLOCK_MONOTONIC,&t1);printf("%ld of %ld glyphs bad, %ld rows, %.1fs; bad by width/8:",bad,tot,badrows,(t1.tv_sec-t0.tv_sec)+(t1.tv_nsec-t0.tv_nsec)/1e9);for(int k=0;k<5;k++)printf(" %ld/%ld",wbad[k],wtot[k]);puts("");return bad!=0;}
